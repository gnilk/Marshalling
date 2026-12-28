// Implements a fairly speedy XML parser in less than 1000 lines of code
#include <string>
#include <cassert>
#include <charconv>
#include <cstdint>

#include "XMLParser.h"

// The tree is traversed (and released) recursively, this protects the stack - threads might not have much of it
#ifndef GNILK_XML_MAX_DEPTH
#define GNILK_XML_MAX_DEPTH 255
#endif

using namespace gnilk::xml;

static const std::string utf8BOM("\xEF\xBB\xBF");

// Helpers..

// Whitespace according to the XML specification.
// Don't use 'isspace', it depends on the locale and may match parts of a multibyte UTF-8 character
static bool IsSpace(int c) {
    return (c == ' ') || (c == '\t') || (c == '\n') || (c == '\r');
}

// Characters allowed in a document, see: https://www.w3.org/TR/xml/#charsets
static bool IsValidCodePoint(uint32_t cp) {
    if (cp < 0x20) return (cp == '\t') || (cp == '\n') || (cp == '\r');
    if (cp <= 0xD7FF) return true;
    if (cp < 0xE000) return false;
    if (cp <= 0xFFFD) return true;
    return (cp >= 0x10000) && (cp <= 0x10FFFF);
}

static void AppendUTF8(std::string &out, uint32_t cp) {
    if (cp < 0x80) {
        out += (char) cp;
    } else if (cp < 0x800) {
        out += (char) (0xC0 | (cp >> 6));
        out += (char) (0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += (char) (0xE0 | (cp >> 12));
        out += (char) (0x80 | ((cp >> 6) & 0x3F));
        out += (char) (0x80 | (cp & 0x3F));
    } else {
        out += (char) (0xF0 | (cp >> 18));
        out += (char) (0x80 | ((cp >> 12) & 0x3F));
        out += (char) (0x80 | ((cp >> 6) & 0x3F));
        out += (char) (0x80 | (cp & 0x3F));
    }
}

// Decode one reference, 'name' is what is between '&' and ';'. Returns false if it is unknown or malformed
static bool DecodeReference(std::string &out, const std::string &name) {
    if (name == "lt") { out += '<'; return true; }
    if (name == "gt") { out += '>'; return true; }
    if (name == "amp") { out += '&'; return true; }
    if (name == "quot") { out += '"'; return true; }
    if (name == "apos") { out += '\''; return true; }

    if ((name.length() < 2) || (name[0] != '#')) return false;
    bool isHex = (name[1] == 'x');
    auto first = name.data() + (isHex ? 2 : 1);
    auto last = name.data() + name.length();

    uint32_t cp = 0;
    auto [ptr, ec] = std::from_chars(first, last, cp, isHex ? 16 : 10);
    if ((ec != std::errc{}) || (ptr != last) || !IsValidCodePoint(cp)) return false;
    AppendUTF8(out, cp);
    return true;
}

// Decode all references, the ones we can't decode are kept as they are
static std::string DecodeReferences(const std::string &str) {
    std::string out;
    out.reserve(str.length());
    size_t idx = 0;
    while (idx < str.length()) {
        if (str[idx] == '&') {
            size_t idxEnd = idx + 1;
            while ((idxEnd < str.length()) && (isalnum((unsigned char) str[idxEnd]) || (str[idxEnd] == '#'))) {
                ++idxEnd;
            }
            if ((idxEnd < str.length()) && (str[idxEnd] == ';') && DecodeReference(out, str.substr(idx + 1, idxEnd - idx - 1))) {
                idx = idxEnd + 1;
                continue;
            }
        }
        out += str[idx++];
    }
    return out;
}

// Literal whitespace is replaced by space and CR LF counts as one, see: https://www.w3.org/TR/xml/#AVNormalize
// Must be done before decoding, whitespace written as a reference (like '&#10;') should be kept
static std::string NormalizeAttribute(const std::string &str) {
    std::string out;
    out.reserve(str.length());
    for (size_t i = 0; i < str.length(); i++) {
        if ((str[i] == '\r') && (i + 1 < str.length()) && (str[i + 1] == '\n')) continue;
        out += IsSpace((unsigned char) str[i]) ? ' ' : str[i];
    }
    return out;
}

XMLParser::XMLParser(const std::string &_data) : data(_data) {
}

XMLParser::XMLParser(const std::string &_data, IParseEvents *eventHandler) : data(_data), pEventHandler(eventHandler) {
}

std::unique_ptr<Document> XMLParser::Load(const std::string &_data, IParseEvents *pEventHandler, ParseError *pOutError) {
    XMLParser p(_data, pEventHandler);
    auto document = p.GetDocument();
    if (pOutError != nullptr) {
        *pOutError = p.GetError();
    }
    return document;
}

void XMLParser::Initialize() {
    attrName = "";
    attrValue = "";
    token = "";

    // FIXME: Why do I need this???
    root = Tag::Create("root");
    pDocument = std::make_unique<Document>();
    pDocument->SetRoot(root);
    tagCurrent = nullptr;
    tagStack.clear();
    error = {};
    idxCurrent = 0;
    if (IsNext(utf8BOM)) {
        idxCurrent = utf8BOM.length();
    }
    state =  psConsume;
    parseMode = pmDOMBuild;
}

std::unique_ptr<Document> XMLParser::GetDocument() {
    Initialize();
    bool result = DoParseData();
    // The document owns the tree, don't keep it alive from here
    tagStack.clear();
    tagCurrent = nullptr;
    root = nullptr;
    if (!result) {
        pDocument = nullptr;
    }
    return std::move(pDocument);
}

bool XMLParser::DoParseData() {
    int c;
    while ((error.code == ParseError::kCode::Ok) && ((c = NextChar()) != EOF)) {
        switch (state) {
            case psConsume:
                stateConsume(c);
                break;
            case psCommentStart : // Make sure we hit '--'
                stateCommentStart(c);
                break;
            case psCommentConsume:  // parse until -->
                stateCommentConsume(c);
                break;
            case psTagHeader : // <?
                stateTagHeader(c);
                break;
            case psTagStart :    // '<'
                stateTagStart(c);
                break;
            case psEndTagStart : // </
                stateEndTagStart(c);
                break;
            case psTagAttributeName :
                stateAttributeName(c);
                break;
            case psTagAttributeValueStart :
                stateAttributeValueStart(c);
                break;
            case psTagAttributeValue :
                stateAttributeValue(c);
                break;
            case psCData:   // parse until ]]>
                stateCData(c);
                break;
            case psDocType:
                stateDTDDocTypeContent(c);
                break;
        }
    }
    if (error.code == ParseError::kCode::Ok) {
        SetErrorFromState();
    }
    return (error.code == ParseError::kCode::Ok);
}

void XMLParser::stateConsume(int c) {
    if (c == '<') {
        CommitContent();
        idxTagStart = idxCurrent - 1;
        int next = PeekNextChar();
        if (next == '/') {        // ? '</' - distinguish between token <  and </
            NextChar(); // consume '/'
            ChangeState(psEndTagStart);
        } else if (next == '!') {
            // Action tag started <!--
            NextChar();
            ChangeState(psCommentStart);
        } else if (next == '?') {
            // Header tag started '<?xml
            NextChar();
            isTagHeader = true;
            ChangeState(psTagHeader);
        } else {
            isTagHeader = false;
            ChangeState(psTagStart);
        }
    } else {
        token += c;
    }
}

void XMLParser::stateCommentStart(int c) {
    static const std::string cdataStart("CDATA[");
    if ((c == '-') && (PeekNextChar() == '-')) {
        NextChar();
        ChangeState(psCommentConsume);
    } else if ((c == '[') && IsNext(cdataStart)) {
        idxCurrent += cdataStart.length();
        ChangeState(psCData);
    } else {
        // DOCTYPE, there are no other declarations - if there is one anyway it is skipped the same way
        Rewind();
        isDocTypeSubset = false;
        docTypeQuote = 0;
        ChangeState(psDocType);
    }
}

void XMLParser::stateTagStart(int c) {
    if (IsSpace(c)) {
        tagCurrent = CreateTag(StringUtilStatic::trim(token));
        token = "";
        ChangeState(psTagAttributeName);
    } else if (c == '/' && PeekNextChar() == '>') {   // catch tags like '<tag/>'
        NextChar(); // consume '>'
        tagCurrent = CreateTag(StringUtilStatic::trim(token));
        token = "";
        CommitEmptyTag();
    } else if (c == '>') {
        tagCurrent = CreateTag(StringUtilStatic::trim(token));
        token = "";
        CommitTag(tagCurrent);
        ChangeState(psConsume);
    } else {
        token += c;
    }

}

void XMLParser::stateEndTagStart(int c) {
    if (IsSpace(c)) {
        // drop them
    } else if (c == '>') {
        std::string tmptok(StringUtilStatic::trim(token));
        token = "";
        EndTag(tmptok);
        ChangeState(psConsume);
    } else {
        token += c;
    }
}

void XMLParser::stateTagHeader(int c) {
    if (IsSpace(c)) {
        // drop them
        tagCurrent = CreateTag(StringUtilStatic::trim(token));
        token = "";
        ChangeState(psTagAttributeName);
    } else if ((c == '?') && (PeekNextChar() == '>')) {
        NextChar();
        tagCurrent = CreateTag(StringUtilStatic::trim(token));
        token = "";
        CommitEmptyTag();
    } else {
        token += c;
    }
}

void XMLParser::stateCommentConsume(int c) {
    static const std::string commentEnd("->");
    if ((c == '-') && IsNext(commentEnd)) {
        idxCurrent += commentEnd.length();
        ChangeState(psConsume);
    }
}

void XMLParser::stateCData(int c) {
    static const std::string cdataEnd("]>");
    if ((c == ']') && IsNext(cdataEnd)) {
        idxCurrent += cdataEnd.length();
        // Verbatim, references are not decoded
        if (!tagStack.empty()) {
            tagStack.back().tag->AppendContent(token);
        }
        token = "";
        ChangeState(psConsume);
    } else {
        token += c;
    }
}

void XMLParser::stateAttributeName(int c) {
    if (IsSpace(c)) return;
    if ((c == '=') && ((PeekNextChar() == '"') || (PeekNextChar() == '\''))) {
        idxValueStart = idxCurrent;
        valueQuoteTerminationCharacter = NextChar(); // consume ' or "
        attrName = token;
        token = "";
        ChangeState(psTagAttributeValue);
    } else if ((c == '=') && (PeekNextChar() == '#')) {
        NextChar(); // consume #
        attrName = token;
        attrValue = "#";
        tagCurrent->AddAttribute(attrName, attrValue);
        token = "";
    } else if ((c == '=') && IsSpace(PeekNextChar())) {
        attrName = token;
        token = "";
        ChangeState(psTagAttributeValueStart);
    } else if ((c == '>') && !isTagHeader) {    // End of tag
        token = "";
        CommitTag(tagCurrent);
        ChangeState(psConsume);
    } else if ((c == '/') && (PeekNextChar() == '>')) {
        NextChar();
        token = "";
        CommitEmptyTag();
    } else if ((c == '?') && (PeekNextChar() == '>')) {
        NextChar();
        token = "";
        CommitEmptyTag();
    } else {
        token += c;
    }
}
void XMLParser::stateAttributeValueStart(int c) {
    if (IsSpace(c)) return;
    if ((c == '\"') || (c == '\'')) {
        idxValueStart = idxCurrent - 1;
        valueQuoteTerminationCharacter = c;
        token = "";
        ChangeState(psTagAttributeValue);
    }
}

void XMLParser::stateAttributeValue(int c) {
    if (c == valueQuoteTerminationCharacter) {
        attrValue = DecodeReferences(NormalizeAttribute(token));
        tagCurrent->AddAttribute(attrName, attrValue);
        ChangeState(psTagAttributeName);
        token = "";
    } else {
        token += c;
    }
}

// Skips the document type including the internal subset, entities declared there are not supported
void XMLParser::stateDTDDocTypeContent(int c) {
    if (docTypeQuote != 0) {
        if (c == docTypeQuote) {
            docTypeQuote = 0;
        }
    } else if ((c == '"') || (c == '\'')) {
        docTypeQuote = c;
    } else if ((c == '<') && IsNext("!--")) {
        // Comments and processing instructions can contain single quotes
        SkipPast("-->");
    } else if ((c == '<') && IsNext("?")) {
        SkipPast("?>");
    } else if (c == '[') {
        isDocTypeSubset = true;
    } else if (c == ']') {
        isDocTypeSubset = false;
    } else if ((c == '>') && !isDocTypeSubset) {
        ChangeState(psConsume);
    }
}

void XMLParser::Rewind() {
    idxCurrent--;
}

int XMLParser::NextChar() {
    if (idxCurrent >= data.length()) return EOF;
    return (unsigned char) data[idxCurrent++];
}

int XMLParser::PeekNextChar() {
    if (idxCurrent >= data.length()) return EOF;
    return (unsigned char) data[idxCurrent];
}

bool XMLParser::IsNext(const std::string &expected) {
    return data.compare(idxCurrent, expected.length(), expected) == 0;
}

// Continue after the terminator or at the end of the data if there is none
void XMLParser::SkipPast(const std::string &terminator) {
    auto pos = data.find(terminator, idxCurrent);
    idxCurrent = (pos == std::string::npos) ? data.length() : pos + terminator.length();
}

void XMLParser::ChangeState(kParseState newState) {
    state = newState;
}

Tag::Ref XMLParser::CreateTag(const std::string &name) {
    return Tag::Create(name);
}

// Ends the closest open tag with this name and anything left open inside of it (like: '<p>text<br></p>')
void XMLParser::EndTag(const std::string &tok) {
    size_t depth = tagStack.size();
    while ((depth > 0) && !StringUtilStatic::equalsIgnoreCase(tagStack[depth - 1].tag->GetName(), tok)) {
        --depth;
    }
    if (depth == 0) {
#ifdef _DEBUG
        printf("WARN: Illegal XML, end-tag has no corrsponding start tag!\n");
#endif
        return;
    }
    while (tagStack.size() >= depth) {
        PopTag();
    }
}

void XMLParser::PopTag() {
    auto popped = tagStack.back().tag;
    tagStack.pop_back();
    if (pEventHandler != nullptr) {
        pEventHandler->EndTag(popped);
    }
}

bool XMLParser::CommitTag(Tag::Ref pTag) {
    if (tagStack.size() >= GNILK_XML_MAX_DEPTH) {
        SetError(ParseError::kCode::ErrMaxDepth, idxTagStart);
        return false;
    }
    if (pEventHandler != nullptr) {
        pEventHandler->StartTag(pTag);
    }
    // Only store in hierarchy if we are building a 'DOM' tree
    if (parseMode == pmDOMBuild) {
        auto parent = tagStack.empty() ? root : tagStack.back().tag;
        pTag->SetParent(parent);
        parent->AddChild(pTag);
    }
    tagStack.push_back({pTag, idxTagStart});
    return true;
}

// Tags without any content, like '<br />' and '<?xml ?>'
void XMLParser::CommitEmptyTag() {
    if (CommitTag(tagCurrent)) {
        PopTag();
    }
    ChangeState(psConsume);
}

// Add the text so far to the innermost open tag, text outside of the top-level tags is dropped
void XMLParser::CommitContent() {
    if (!tagStack.empty()) {
        tagStack.back().tag->AppendContent(DecodeReferences(token));
    }
    token = "";
}

void XMLParser::SetError(ParseError::kCode code, size_t idxError) {
    error.code = code;
    error.line = 1;
    error.column = 1;
    size_t idx = (data.compare(0, utf8BOM.length(), utf8BOM) == 0) ? utf8BOM.length() : 0;
    for (; idx < idxError; idx++) {
        if (data[idx] == '\n') {
            error.line++;
            error.column = 1;
        } else if ((data[idx] & 0xC0) != 0x80) {    // don't count UTF-8 continuation bytes
            error.column++;
        }
    }
}

// Called when out of data, anything but 'psConsume' without open tags means we ended in the middle of something
void XMLParser::SetErrorFromState() {
    switch (state) {
        case psConsume:
            if (!tagStack.empty()) {
                SetError(ParseError::kCode::ErrMissingEndTag, tagStack.back().idxStart);
            }
            break;
        case psCommentStart:
        case psTagHeader:
        case psTagStart:
        case psEndTagStart:
        case psTagAttributeName:
        case psTagAttributeValueStart:
            SetError(ParseError::kCode::ErrUnterminatedTag, idxTagStart);
            break;
        case psTagAttributeValue:
            SetError(ParseError::kCode::ErrUnterminatedAttribute, idxValueStart);
            break;
        case psCommentConsume:
            SetError(ParseError::kCode::ErrUnterminatedComment, idxTagStart);
            break;
        case psCData:
            SetError(ParseError::kCode::ErrUnterminatedCData, idxTagStart);
            break;
        case psDocType:
            SetError(ParseError::kCode::ErrUnterminatedDocType, idxTagStart);
            break;
    }
}

//////////////////
// Error implementation
static std::string ErrToString(ParseError::kCode code) {
    switch (code) {
        case ParseError::kCode::Ok:
            return "Ok";
        case ParseError::kCode::ErrUnterminatedTag:
            return "Unterminated tag";
        case ParseError::kCode::ErrUnterminatedAttribute:
            return "Unterminated attribute value";
        case ParseError::kCode::ErrUnterminatedComment:
            return "Unterminated comment";
        case ParseError::kCode::ErrUnterminatedCData:
            return "Unterminated CDATA";
        case ParseError::kCode::ErrUnterminatedDocType:
            return "Unterminated DOCTYPE";
        case ParseError::kCode::ErrMissingEndTag:
            return "Missing end tag";
        case ParseError::kCode::ErrMaxDepth:
            return "Too many nested tags";
    }
    return "Unknown";
}

std::string ParseError::ToString() const {
    return std::to_string(line) + ":" + std::to_string(column) + ": " + ErrToString(code);
}

//////////////////
// Tag implementation
Tag::Tag(const std::string &_name) : name(_name) {
    content.clear();
}

void Tag::AddAttribute(const std::string &_name, const std::string &_value) {
    attributes.push_back(Attribute::Create(_name, _value));
}

void Tag::AddChild(Tag::Ref tag) {
    assert((tag->GetParent() != nullptr));
    children.push_back(tag);
}

void Tag::SetParent(Tag::Ref tag) {
    parent = tag;
}

Tag::Ref Tag::GetParent() {
    return parent.lock();
}


bool Tag::HasContent() {
    return (!GetTrimmedContent().empty());
}

std::string Tag::GetTrimmedContent() {
    std::string trimmed = content;
    return StringUtilStatic::trim(trimmed);
}


std::string Tag::ToString() {
    return std::string(name + " (" + content + ")");
}

bool Tag::HasAttribute(const std::string &attrName) {
    auto it = attributes.begin();
    while (it != attributes.end()) {
        auto pAttribute = *it;
        if (pAttribute->GetName() == attrName) return true;
        ++it;

    }
    return false;
}

std::string Tag::GetAttributeValue(const std::string &attrName, const std::string &defValue) {
    auto it = attributes.begin();
    while (it != attributes.end()) {
        auto pAttribute = *it;
        if (pAttribute->GetName() == attrName) {
            return pAttribute->GetValue();
        }
        ++it;
    }
    return defValue;
}

Tag::Ref Tag::GetFirstChild(const std::string &childName) {
    auto it = children.begin();
    while (it != children.end()) {
        auto child = *it;
        if (child->GetName() == childName) return child;
        ++it;
    }
    return nullptr;
}

// Get a child with a specific attribute and value
Tag::Ref Tag::GetChildWithAttributeValue(const std::string &childName, const std::string &attribute, const std::string &value) {
    for (auto &child : children) {
        if (child->GetName() != childName) continue;
        if (!child->HasAttribute(attribute)) continue;
        if (child->GetAttributeValue(attribute, "") == value) {
            return child;
        }
    }
    return nullptr;
}

// -- Document container
Document::Document() {
    root = nullptr;
}

void Document::Traverse(const OnTagDelegate& startHandler, const OnTagDelegate &endHandler) {
    TraverseNodes(startHandler, endHandler, root->GetChildren());
}

void Document::TraverseFromNode(const Tag::Ref& node, const OnTagDelegate& startHandler, const OnTagDelegate &endHandler) {
    TraverseNodes(startHandler, endHandler, node->GetChildren());
}


void Document::TraverseNodes(const OnTagDelegate& startHandler, const OnTagDelegate& endHandler, const std::list<Tag::Ref> &tags) {
    auto it = tags.begin();
    while (it != tags.end()) {
        auto tag = *it;
        startHandler(tag, tag->GetAttributes());
        TraverseNodes(startHandler, endHandler, tag->GetChildren());
        endHandler(tag, tag->GetAttributes());
        ++it;
    }
}

std::string Document::IndentString(int depth) {
    std::string s = "";
    for (int i = 0; i < depth; i++) s += " ";
    return s;
}

// DEBUG HELPER!
void Document::DumpTagTree(const Tag::Ref& fromNode, int depth) {
    std::string indent = IndentString(depth);
    //System.out.println(indent+"T:"+root->getName());
    printf("%sT:%s\n", indent.c_str(), fromNode->GetName().c_str());
    auto &tags = fromNode->GetChildren();

    auto it = tags.begin();
    while (it != tags.end()) {
        auto child = *it;
        DumpTagTree(child, depth + 2);
        ++it;
    }
}



/////////////////////////////////////////////////////////////////////////////////
///////// -------- Class StringUtil
/////////////////////////////////////////////////////////////////////////////////
std::string StringUtilStatic::whiteSpaces(" \f\n\r\t\v");

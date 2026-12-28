//
// Created by gnilk on 19.12.2025.
//
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <type_traits>
#include <testinterface.h>
#include "../src/XMLParser.h"

using namespace gnilk;

extern "C" int test_xmlparser_attrib_whitespace(ITesting *t) {
    static std::string data = "<node field = \"value\" />";
    auto doc = xml::XMLParser::Load(data);
    TR_ASSERT(t, doc != nullptr);
    auto root = doc->GetRoot();
    TR_ASSERT(t, root != nullptr);
    auto node = root->GetFirstChild("node");
    TR_ASSERT(t, node != nullptr);
    auto value = node->GetAttributeValue("field", "not_this");
    TR_ASSERT(t, value == "value");

    return kTR_Pass;
}

extern "C" int test_xmlparser_attrib_singlquote(ITesting *t) {
    static std::string data = "<node field=\'value\' />";
    auto doc = xml::XMLParser::Load(data);
    TR_ASSERT(t, doc != nullptr);
    auto root = doc->GetRoot();
    TR_ASSERT(t, root != nullptr);
    auto node = root->GetFirstChild("node");
    TR_ASSERT(t, node != nullptr);
    auto value = node->GetAttributeValue("field", "not_this");
    TR_ASSERT(t, value == "value");

    return kTR_Pass;
}

// Ok
extern "C" int test_xmlparser_attrib_single(ITesting *t) {
    static std::string data = "<node field=\"value\" />";
    auto doc = xml::XMLParser::Load(data);
    TR_ASSERT(t, doc != nullptr);
    auto root = doc->GetRoot();
    TR_ASSERT(t, root != nullptr);
    auto node = root->GetFirstChild("node");
    TR_ASSERT(t, node != nullptr);
    auto value = node->GetAttributeValue("field", "not_this");
    TR_ASSERT(t, value == "value");

    return kTR_Pass;
}

// ok
extern "C" int test_xmlparser_attrib_mixed(ITesting *t) {
    static std::string data = "<node field='value\" />";

    // Should fail.
    auto doc = xml::XMLParser::Load(data);
    TR_ASSERT(t, doc == nullptr);

    return kTR_Pass;
}

// Ok..
extern "C" int test_xmlparser_attrib_multi(ITesting *t) {
    static std::string data = "<node field=\"value\" field2=\"value2\"/>";
    auto doc = xml::XMLParser::Load(data);
    TR_ASSERT(t, doc != nullptr);
    auto root = doc->GetRoot();
    TR_ASSERT(t, root != nullptr);
    auto node = root->GetFirstChild("node");
    TR_ASSERT(t, node != nullptr);
    std::string value;
    value = node->GetAttributeValue("field", "not_this");
    TR_ASSERT(t, value == "value");

    value = node->GetAttributeValue("field2", "not_this");
    TR_ASSERT(t, value == "value2");

    return kTR_Pass;
}

extern "C" int test_xmlparser_nested_one(ITesting *t) {
    static std::string data = "<?xml version=\"1.0\"?>\n"
                                 "<event version=\"2.0\" type=\"a-f-A-M-F\" uid=\"drone-cc-app\" time=\"2025-12-16T08:30:28.045Z\" start=\"2025-12-16T08:30:28.045Z\" stale=\"2025-12-16T08:32:28.045Z\" how=\"m-g\">\n"
                                 "        <detail>\n"
                                 "                <__tracker_cmd cmd=\"lock\" target_id=\"1\"/>\n"
                                 "                <contact callsign=\"drone-cc-app\"/>\n"
                                 "        </detail>\n"
                                 "</event>";

    // Just interested if parsing went fine...
    auto doc = xml::XMLParser::Load(data);
    TR_ASSERT(t, doc != nullptr);
    auto root = doc->GetRoot();
    TR_ASSERT(t, root != nullptr);
    auto node = root->GetFirstChild("event");
    TR_ASSERT(t, node != nullptr);

    return kTR_Pass;
}

// Load 'data' and return the first top-level element with the given name, the document must outlive the tag
static xml::Tag::Ref LoadAndFind(std::unique_ptr<xml::Document> &doc, const std::string &data, const std::string &name) {
    doc = xml::XMLParser::Load(data);
    if (doc == nullptr) return nullptr;
    return doc->GetRoot()->GetFirstChild(name);
}

//
// Character references
//
extern "C" int test_xmlparser_charref_content(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, "<n>&lt;&gt;&amp;&quot;&apos; A&#45;&#x3e;B &#x2014; &#x1F600;</n>", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetContent() == "<>&\"' A->B \xE2\x80\x94 \xF0\x9F\x98\x80");
    return kTR_Pass;
}

extern "C" int test_xmlparser_charref_attribute(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, "<n v=\"&lt;&gt;&amp;&quot;&apos;&#45;&#xe5;\" />", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetAttributeValue("v", "") == "<>&\"'-\xC3\xA5");
    return kTR_Pass;
}

// Decoded once only, the result of a reference is never decoded again
extern "C" int test_xmlparser_charref_once(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, "<n>&amp;lt; &#38;gt;</n>", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetContent() == "&lt; &gt;");
    return kTR_Pass;
}

// Unknown, malformed and illegal references are kept as they are
extern "C" int test_xmlparser_charref_invalid(ITesting *t) {
    static const std::string refs[] = {
        "&nbsp;", "&", "&&", "a & b", "&;", "&lt", "&#;", "&#x;", "&#xZZ;", "&#12a;", "&#-45;", "&#X41;",
        "&#0;", "&#xD800;", "&#xFFFE;", "&#x110000;", "&#99999999999999999999;",
    };
    for (auto &ref : refs) {
        std::unique_ptr<xml::Document> doc;
        auto node = LoadAndFind(doc, "<n v=\"" + ref + "\" >" + ref + "</n>", "n");
        TR_ASSERT(t, node != nullptr);
        TR_ASSERT(t, node->GetContent() == ref);
        TR_ASSERT(t, node->GetAttributeValue("v", "") == ref);
    }
    return kTR_Pass;
}

// Literal whitespace in an attribute is a space (CR LF is one), whitespace from a reference is kept
extern "C" int test_xmlparser_attrib_normalize(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, "<n v=\" a\tb\nc\r\nd  e&#10;&#9;&#13;f \" />", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetAttributeValue("v", "") == " a b c d  e\n\t\rf ");
    return kTR_Pass;
}

//
// Tag API
//
extern "C" int test_xmlparser_tree_released(ITesting *t) {
    std::weak_ptr<xml::Tag> weakRoot;
    std::weak_ptr<xml::Tag> weakChild;
    {
        auto doc = xml::XMLParser::Load("<a ><b >text</b></a>");
        TR_ASSERT(t, doc != nullptr);
        auto a = doc->GetRoot()->GetFirstChild("a");
        TR_ASSERT(t, a != nullptr);
        auto b = a->GetFirstChild("b");
        TR_ASSERT(t, b != nullptr);
        // Must still be able to navigate upwards
        TR_ASSERT(t, b->GetParent() == a);
        TR_ASSERT(t, a->GetParent() == doc->GetRoot());
        weakRoot = doc->GetRoot();
        weakChild = b;
    }
    TR_ASSERT(t, weakRoot.expired());
    TR_ASSERT(t, weakChild.expired());
    return kTR_Pass;
}

extern "C" int test_xmlparser_child_with_attrib(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    auto list = LoadAndFind(doc, "<list ><other id=\"2\" /><item /><item id=\"1\" /><item id=\"2\" n=\"x\" /></list>", "list");
    TR_ASSERT(t, list != nullptr);
    auto item = list->GetChildWithAttributeValue("item", "id", "2");
    TR_ASSERT(t, item != nullptr);
    TR_ASSERT(t, item->GetName() == "item");
    TR_ASSERT(t, item->GetAttributeValue("n", "") == "x");
    TR_ASSERT(t, list->GetChildWithAttributeValue("item", "id", "3") == nullptr);
    TR_ASSERT(t, list->GetChildWithAttributeValue("list", "id", "2") == nullptr);
    return kTR_Pass;
}

// The default is commonly a temporary, so a reference to it must never be returned
extern "C" int test_xmlparser_attrib_default(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, "<n />", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, !std::is_reference_v<decltype(node->GetAttributeValue("missing", "default"))>);
    TR_ASSERT(t, node->GetAttributeValue("missing", "default") == "default");
    return kTR_Pass;
}

//
// Markup
//
extern "C" int test_xmlparser_attrib_quote_in_name(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    // Only a quote following '=' starts a value
    auto node = LoadAndFind(doc, "<n a'b=\"value\" />", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetAttributeValue("a'b", "not_this") == "value");
    return kTR_Pass;
}

extern "C" int test_xmlparser_doctype(ITesting *t) {
    static const std::string docTypes[] = {
        "<!DOCTYPE svg>",
        "<!doctype svg>",
        "<!DOCTYPE svg PUBLIC \"-//W3C//DTD SVG 1.1//EN\"\n \"http://www.w3.org/svg11.dtd\">",
        "<!DOCTYPE svg SYSTEM 'a>b[c'>",
        "<!DOCTYPE svg [ <!ELEMENT svg ANY> <!ENTITY e \"]>\"> ]>",
        "<!DOCTYPE svg [ <!-- don't stop ]> here --> <?pi don't ]> ?> <!ELEMENT svg ANY> ] >",
    };
    for (auto &docType : docTypes) {
        std::unique_ptr<xml::Document> doc;
        auto svg = LoadAndFind(doc, docType + "<svg ><g id=\"1\" /></svg>", "svg");
        TR_ASSERT(t, svg != nullptr);
        TR_ASSERT(t, doc->GetRoot()->GetChildren().size() == 1);
        TR_ASSERT(t, svg->GetFirstChild("g") != nullptr);
    }
    return kTR_Pass;
}

extern "C" int test_xmlparser_comment(ITesting *t) {
    static const std::string comments[] = {
        "<!---->",
        "<!-- DOMNode > DO -->",
        "<!-- a-b -> c <x> -->",
        "<!--> still a comment -->",
        "<!-- a - b\n -->",
    };
    for (auto &comment : comments) {
        std::unique_ptr<xml::Document> doc;
        auto node = LoadAndFind(doc, "<n >" + comment + "<x id=\"1\" />one" + comment + "two</n>", "n");
        TR_ASSERT(t, node != nullptr);
        TR_ASSERT(t, node->GetChildren().size() == 1);
        TR_ASSERT(t, node->GetFirstChild("x")->GetAttributeValue("id", "") == "1");
        // A comment does not show up in the text
        TR_ASSERT(t, node->GetContent() == "onetwo");
    }
    return kTR_Pass;
}

// Only '-->' ends a comment, nothing inside of it is interpreted
static bool IsCommentSkipped(const std::string &comment) {
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, comment + "<n id=\"1\" />", "n");
    return (node != nullptr) && (doc->GetRoot()->GetChildren().size() == 1);
}

extern "C" int test_xmlparser_comment_do(ITesting *t) {
    TR_ASSERT(t, IsCommentSkipped("<!-- DOMNode > <x id=\"2\" /> -->"));
    return kTR_Pass;
}

extern "C" int test_xmlparser_comment_arrow(ITesting *t) {
    TR_ASSERT(t, IsCommentSkipped("<!-- a-b -> <x id=\"2\" /> -->"));
    return kTR_Pass;
}

extern "C" int test_xmlparser_cdata(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, "<n >a&lt;<![CDATA[ <b>&amp;</b> ]] > ]]]>&gt;c</n>", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetChildren().empty());
    TR_ASSERT(t, node->GetContent() == "a< <b>&amp;</b> ]] > ]>c");
    return kTR_Pass;
}

extern "C" int test_xmlparser_content_exact(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, "<n >  two \n\t</n>", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetContent() == "  two \n\t");
    TR_ASSERT(t, node->GetTrimmedContent() == "two");
    return kTR_Pass;
}

extern "C" int test_xmlparser_content_mixed(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, "<n >one <b >bold</b> two<i id=\"1\" /> three</n>", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetContent() == "one  two three");
    TR_ASSERT(t, node->GetFirstChild("b")->GetContent() == "bold");
    TR_ASSERT(t, node->GetChildren().size() == 2);
    return kTR_Pass;
}

// Whitespace used for indentation is not regarded as content
extern "C" int test_xmlparser_content_indentation(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, "<n >\n  <b >x</b>\n</n>", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, !node->HasContent());
    TR_ASSERT(t, node->GetFirstChild("b")->HasContent());
    return kTR_Pass;
}

extern "C" int test_xmlparser_empty_element(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    // What follows an empty element is a sibling
    auto node = LoadAndFind(doc, "<n><a/><b/><c>x</c></n>", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetChildren().size() == 3);
    TR_ASSERT(t, node->GetFirstChild("c") != nullptr);
    TR_ASSERT(t, node->GetFirstChild("c")->GetContent() == "x");
    return kTR_Pass;
}

extern "C" int test_xmlparser_end_tag_unbalanced(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    // Surplus end tags are ignored
    auto node = LoadAndFind(doc, "</x></y></root></z><n ></b><a >x</a></n></n></n>", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetFirstChild("a") != nullptr);

    // An end tag also ends anything left open inside of it
    auto p = LoadAndFind(doc, "<d ><p >one<br ></p><q >two</q></d>", "d");
    TR_ASSERT(t, p != nullptr);
    TR_ASSERT(t, p->GetChildren().size() == 2);
    TR_ASSERT(t, p->GetFirstChild("q") != nullptr);
    return kTR_Pass;
}

extern "C" int test_xmlparser_processing_instruction(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, "<?xml version=\"1.0\"?><?short?><?code a > b ?><n >x</n>", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetContent() == "x");
    TR_ASSERT(t, doc->GetRoot()->GetFirstChild("xml") != nullptr);
    TR_ASSERT(t, doc->GetRoot()->GetFirstChild("xml")->GetAttributeValue("version", "") == "1.0");
    return kTR_Pass;
}

//
// Errors
//
extern "C" int test_xmlparser_error_position(ITesting *t) {
    using kCode = xml::ParseError::kCode;
    // The '|' marks where the error should be reported, it is not part of the document
    static const struct {
        std::string data;
        kCode code;
    } errors[] = {
        {"|<a", kCode::ErrUnterminatedTag},
        {"<a>\n  |</a", kCode::ErrUnterminatedTag},
        {"<a>\n |<b c=\"d\" ", kCode::ErrUnterminatedTag},
        {"\n|<?xml ", kCode::ErrUnterminatedTag},
        {"<a>\n<b c=\"d\" e=|\"f></b></a>", kCode::ErrUnterminatedAttribute},
        {"<a b = |'c\" />", kCode::ErrUnterminatedAttribute},
        {"<a>|<!-- x </a>", kCode::ErrUnterminatedComment},
        {"<a>\r\n\r\n\xC3\xA5\xE2\x80\x94|<![CDATA[ x </a>", kCode::ErrUnterminatedCData},
        {"\xEF\xBB\xBF|<!DOCTYPE a [ > <a></a>", kCode::ErrUnterminatedDocType},
        {"|<a>text", kCode::ErrMissingEndTag},
        {"|<a>\n<b></b>", kCode::ErrMissingEndTag},
        {"<a>\n|<b><c/>", kCode::ErrMissingEndTag},
    };
    for (auto &expected : errors) {
        auto data = expected.data;
        auto mark = data.find('|');
        data.erase(mark, 1);
        // Calculate line and column from what is in front of the mark
        size_t line = 1;
        size_t column = 1;
        for (auto ch : data.substr(0, mark)) {
            if (ch == '\n') {
                line++;
                column = 1;
            } else if (((ch & 0xC0) != 0x80) && (ch != '\xEF')) {     // The only 0xEF is the BOM
                column++;
            }
        }

        xml::ParseError error;
        auto doc = xml::XMLParser::Load(data, nullptr, &error);
        TR_ASSERT(t, doc == nullptr);
        TR_ASSERT(t, error.code == expected.code);
        TR_ASSERT(t, error.line == line);
        TR_ASSERT(t, error.column == column);
    }
    return kTR_Pass;
}

extern "C" int test_xmlparser_error_reset(ITesting *t) {
    xml::ParseError error;
    TR_ASSERT(t, xml::XMLParser::Load("<a>\n <b", nullptr, &error) == nullptr);
    TR_ASSERT(t, error.ToString() == "2:2: Unterminated tag");
    TR_ASSERT(t, xml::XMLParser::Load("<a></a>", nullptr, &error) != nullptr);
    TR_ASSERT(t, error.code == xml::ParseError::kCode::Ok);
    return kTR_Pass;
}

extern "C" int test_xmlparser_error_depth(ITesting *t) {
    auto nested = [](size_t depth) {
        std::string data;
        for (size_t i = 0; i < depth; i++) data += "<a>";
        for (size_t i = 0; i < depth; i++) data += "</a>";
        return data;
    };
    xml::ParseError error;
    // The limit must be low enough for the tree to be released without running out of stack
    TR_ASSERT(t, xml::XMLParser::Load(nested(255), nullptr, &error) != nullptr);
    TR_ASSERT(t, xml::XMLParser::Load(nested(256), nullptr, &error) == nullptr);
    TR_ASSERT(t, error.code == xml::ParseError::kCode::ErrMaxDepth);
    TR_ASSERT(t, xml::XMLParser::Load(nested(100000), nullptr, &error) == nullptr);
    TR_ASSERT(t, error.code == xml::ParseError::kCode::ErrMaxDepth);
    return kTR_Pass;
}

// The parser keeps its own copy of the data and can be used more than once
extern "C" int test_xmlparser_reuse(ITesting *t) {
    xml::XMLParser parser(std::string("<n >this is a text which is too long for the small string optimization</n>"));
    for (int i = 0; i < 2; i++) {
        auto doc = parser.GetDocument();
        TR_ASSERT(t, doc != nullptr);
        TR_ASSERT(t, doc->GetRoot()->GetChildren().size() == 1);
        std::weak_ptr<xml::Tag> weakRoot = doc->GetRoot();
        doc = nullptr;
        TR_ASSERT(t, weakRoot.expired());
    }
    return kTR_Pass;
}

namespace {
    class TestParseEvents : public xml::IParseEvents {
    public:
        void StartTag(xml::Tag::Ref pTag) override { events += "<" + pTag->GetName(); }
        void EndTag(xml::Tag::Ref pTag) override { events += ">" + pTag->GetName(); }
        void ContentTag(xml::Tag::Ref, const std::string &) override {}
    public:
        std::string events;
    };
}

// Every start must have a matching end
extern "C" int test_xmlparser_events(ITesting *t) {
    TestParseEvents handler;
    auto doc = xml::XMLParser::Load("<?xml version=\"1.0\"?><a><b/><c id=\"1\" /><d>x</d><e></a>", &handler);
    TR_ASSERT(t, doc != nullptr);
    TR_ASSERT(t, handler.events == "<xml>xml<a<b>b<c>c<d>d<e>e>a");
    return kTR_Pass;
}

//
// Encoding
//
extern "C" int test_xmlparser_utf8(ITesting *t) {
    // Contains the bytes 0x85 and 0xA0, which are whitespace to 'isspace' in some locales
    const std::string text = "\xC3\xA0\xC3\x85 \xE2\x80\x94 \xF0\x9F\x98\x80";
    const std::string name = "\xC3\xA0\xC3\x85";
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, "\xEF\xBB\xBF<" + name + " " + name + "=\"" + text + "\" >" + text + "</" + name + ">", name);
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetContent() == text);
    TR_ASSERT(t, node->GetAttributeValue(name, "") == text);
    return kTR_Pass;
}

// 0xFF is not valid UTF-8 but it is not the end of the file either
extern "C" int test_xmlparser_byte_ff(ITesting *t) {
    std::unique_ptr<xml::Document> doc;
    auto node = LoadAndFind(doc, "<n >a\xFF" "b</n>", "n");
    TR_ASSERT(t, node != nullptr);
    TR_ASSERT(t, node->GetContent() == "a\xFF" "b");
    return kTR_Pass;
}

//
// Real output from Graphviz 16.1.2
//
static xml::Tag::Ref FindById(const xml::Tag::Ref &from, const std::string &id) {
    for (auto &child : from->GetChildren()) {
        if (child->GetAttributeValue("id", "") == id) return child;
        auto found = FindById(child, id);
        if (found != nullptr) return found;
    }
    return nullptr;
}

extern "C" int test_xmlparser_graphviz(ITesting *t) {
    // Copied to the build directory by CMake, this is where the tests are executed
    std::ifstream file("data/graphviz.svg", std::ios::binary);
    TR_ASSERT(t, file.is_open());
    std::stringstream buffer;
    buffer << file.rdbuf();

    std::unique_ptr<xml::Document> doc;
    auto svg = LoadAndFind(doc, buffer.str(), "svg");
    TR_ASSERT(t, svg != nullptr);
    TR_ASSERT(t, svg->GetAttributeValue("viewBox", "") == "0.00 0.00 240.00 157.00");

    auto row = FindById(svg, "a_r1");
    TR_ASSERT(t, row != nullptr);
    auto rowLink = row->GetFirstChild("a");
    TR_ASSERT(t, rowLink != nullptr);
    TR_ASSERT(t, rowLink->GetAttributeValue("xlink:title", "") == "+ Load()");
    TR_ASSERT(t, rowLink->GetAttributeValue("xlink:href", "") == "src/Core/Document.cpp#L42");
    auto rowText = rowLink->GetFirstChild("text");
    TR_ASSERT(t, rowText != nullptr);
    TR_ASSERT(t, rowText->GetContent() == "+ std::vector<int> Load()");

    // The row is nested inside the link of the table
    auto table = FindById(svg, "a_t_Document");
    TR_ASSERT(t, table != nullptr);
    auto tableLink = table->GetFirstChild("a");
    TR_ASSERT(t, tableLink != nullptr);
    TR_ASSERT(t, tableLink->GetAttributeValue("xlink:title", "") == "Document");
    TR_ASSERT(t, row->GetParent() == tableLink);

    auto edge = FindById(svg, "edge1");
    TR_ASSERT(t, edge != nullptr);
    TR_ASSERT(t, edge->GetFirstChild("title") != nullptr);
    TR_ASSERT(t, edge->GetFirstChild("title")->GetContent() == "DOMNode->gedit::Document");
    return kTR_Pass;
}

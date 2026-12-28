#ifndef GNILK_XML_PARSER
#define GNILK_XML_PARSER

// Implements a fairly speedy XML parser
#include <string>
#include <list>
#include <stack>
#include <vector>
#include <functional>
#include <memory>

namespace gnilk {
    namespace xml {

        //
        // Classes in reverse order - due to internal type-declaration...  sometimes I do dislike the C++ type system
        //

        // Defines an attribute within an XML tag; like '<tag attribute="value" />'
        class Attribute {
        public:
            using Ref = std::shared_ptr<Attribute>;
        public:
            Attribute() = delete;
            explicit Attribute(const std::string &_name, const std::string &_value) : name(_name), value(_value) {}

            virtual ~Attribute() = default;

            static Attribute::Ref Create(const std::string &_name, const std::string &_value) {
                return std::make_shared<Attribute>(_name, _value);
            }

            const std::string &GetName() { return name; }
            void SetName(std::string &_name) { name = _name; }

            const std::string &GetValue() { return value; }
            void SetValue(std::string &_value) { value = _value; }
        private:
            std::string name;
            std::string value;
        };

        // defines a tag w/wo content and attributes
        class Tag  {
        public:
            using Ref = std::shared_ptr<Tag>;
        public:

            static Tag::Ref Create(const std::string&_name) {
                return std::make_shared<Tag>(_name);
            }


            Tag() = delete;
            explicit Tag(const std::string &_name);
            virtual ~Tag() = default;

            // True if there is anything but whitespace in the content
            bool HasContent();
            std::string ToString();

            void AddAttribute(const std::string &_name, const std::string &_value);
            void AddChild(Tag::Ref tag);
            void SetParent(Tag::Ref tag);
            Tag::Ref GetParent();

            const std::string &GetName() { return name; }

            // All text directly inside this tag, exactly as written but with references decoded.
            // Text on both sides of a child is joined - the position relative to the children is not kept.
            const std::string &GetContent() { return content; }
            // Same as above but without leading/trailing whitespace
            std::string GetTrimmedContent();
            void SetContent(std::string &_content) { content = _content; }
            void AppendContent(const std::string &_content) { content += _content; }

            bool HasAttribute(const std::string &attrName);
            std::string GetAttributeValue(const std::string &attrName, const std::string &defValue);
            std::list<Attribute::Ref> &GetAttributes() { return attributes; }

            const std::list<Tag::Ref> &GetChildren() { return children; }
            Tag::Ref GetFirstChild(const std::string &childName);
            Tag::Ref GetChildWithAttributeValue(const std::string &childName, const std::string &attribute, const std::string &value);

        private:
            std::string name;
            std::string content;

            std::list<Attribute::Ref> attributes;
            std::list<Tag::Ref> children;
            std::weak_ptr<Tag> parent;      // the parent owns the child, not the other way around
        };

        typedef std::function<void(Tag::Ref tag, std::list<Attribute::Ref> &attributes)> OnTagDelegate;


        // Document container
        class Document {
        public:
            using Ref = std::shared_ptr<Document>;
        public:
            Document();
            virtual ~Document() = default;

            static Document::Ref Create() {
                return std::make_shared<Document>();
            }

            Tag::Ref GetRoot() { return root; };

            void Traverse(const OnTagDelegate &startHandler, const OnTagDelegate &endHandler);
            void TraverseFromNode(const Tag::Ref &node, const OnTagDelegate &startHandler, const OnTagDelegate &endHandler);
            void SetRoot(Tag::Ref pRoot) { root = pRoot; }
            void DumpTagTree(const Tag::Ref &root, int depth);
        protected:
            void TraverseNodes(const OnTagDelegate &startHandler, const OnTagDelegate &endHandler, const std::list<Tag::Ref> &tags);
            std::string IndentString(int depth);
        protected:
            Tag::Ref root;
        };

        // If you want to use 'event based' parsing - you can supply this to either CTOR or Load in the parser.
        // this will make the parser operate more like a 'SAX' type of parser...
        class IParseEvents
        {
        public:
            virtual void StartTag(Tag::Ref pTag) = 0;
            virtual void EndTag(Tag::Ref pTag) = 0;
            virtual void ContentTag(Tag::Ref pTag, const std::string &content) = 0;
        };

        // Describes why and where parsing failed
        struct ParseError {
            enum class kCode {
                Ok,
                ErrUnterminatedTag,
                ErrUnterminatedAttribute,
                ErrUnterminatedComment,
                ErrUnterminatedCData,
                ErrUnterminatedDocType,
                ErrMissingEndTag,
                ErrMaxDepth,
            };

            kCode code = kCode::Ok;
            // Start of the offending item, first line/column is 1 and columns are counted in characters (not bytes)
            size_t line = 0;
            size_t column = 0;

            // Formatted as 'line:column: reason'
            std::string ToString() const;
        };

        //
        // XMLParser, use CTOR or 'Load' function to parse a document
        // Either call the static function 'Load' or use CTOR+GetDocument to retrieve parse it...
        //
        class XMLParser {
        protected:
            enum kParseState {
                psConsume,
                psTagStart,
                psEndTagStart,
                psTagAttributeName,
                psTagAttributeValue,
                psTagAttributeValueStart,
                psTagHeader,
                psCommentStart,
                psCommentConsume,
                psCData,
                psDocType,
            };
            // This is not used...
            enum kParseMode {
                pmStream,
                pmDOMBuild,
            };
            // A tag for which the end has not yet been seen
            struct OpenTag {
                Tag::Ref tag;
                size_t idxStart;
            };
            /////////
        public:
            XMLParser(const std::string &_data);
            XMLParser(const std::string &_data, IParseEvents *pEventHandler);
            std::unique_ptr<Document> GetDocument();

            // Tells what went wrong when 'GetDocument' returns nullptr
            const ParseError &GetError() const { return error; }

            static std::unique_ptr<Document> Load(const std::string &_data, IParseEvents *pEventHandler = nullptr, ParseError *pOutError = nullptr);
        protected:
            void Initialize();
            bool DoParseData();
            void ChangeState(kParseState newState);
            Tag::Ref CreateTag(const std::string &name);
            void EndTag(const std::string &tok);
            void PopTag();
            bool CommitTag(Tag::Ref pTag);
            void CommitEmptyTag();
            void CommitContent();
            void SetError(ParseError::kCode code, size_t idxError);
            void SetErrorFromState();
            void Rewind();
            int NextChar();
            int PeekNextChar();
            bool IsNext(const std::string &expected);
            void SkipPast(const std::string &terminator);
        protected:
            void stateConsume(int c);
            void stateCommentStart(int c);
            void stateTagStart(int c);
            void stateEndTagStart(int c);
            void stateTagHeader(int c);
            void stateCommentConsume(int c);
            void stateCData(int c);
            void stateAttributeName(int c);
            void stateAttributeValueStart(int c);
            void stateAttributeValue(int c);
            void stateDTDDocTypeContent(int c);
        protected:
            // Global parsing stuff
            Tag::Ref tagCurrent = {};
            std::string attrName = {};
            std::string attrValue = {};

        protected:
            std::unique_ptr<Document> pDocument = {};
            Tag::Ref root = {};
            kParseState state = {};
            kParseState stateAfterWhiteSpace = {};
            kParseMode parseMode = {};
            std::vector<OpenTag> tagStack = {};
            size_t idxCurrent = {};
            size_t idxTagStart = {};            // start of current markup, i.e. the '<'
            size_t idxValueStart = {};          // start of current attribute value, i.e. the quote
            const std::string data;             // Set in CTOR, a copy as the parser can outlive a temporary
            IParseEvents *pEventHandler = {};
            // parser variables
            std::string token = {};
            int valueQuoteTerminationCharacter = {};
            bool isTagHeader = {};              // current tag is '<? ... ?>'
            bool isDocTypeSubset = {};          // inside '[ ... ]' of the DOCTYPE
            int docTypeQuote = {};              // terminating quote when inside a DOCTYPE literal, otherwise 0
            ParseError error = {};
        };


        // Helper class for string operations
        class StringUtilStatic {
        private:
            static std::string whiteSpaces;
        public:
            static void trimRight(std::string &str, const std::string &trimChars = whiteSpaces) {
                std::string::size_type pos = str.find_last_not_of(trimChars);
                str.erase(pos + 1);
            }

            static void trimLeft(std::string &str, const std::string &trimChars = whiteSpaces) {
                std::string::size_type pos = str.find_first_not_of(trimChars);
                str.erase(0, pos);
            }

            static std::string &trim(std::string &str, const std::string &trimChars = whiteSpaces) {
                trimRight(str, trimChars);
                trimLeft(str, trimChars);
                return str;
            }

            static std::string toLower(std::string s) {
                std::string res = "";
                for (size_t i = 0; i < s.length(); i++) {
                    res += ((char) tolower((unsigned char) s.at(i)));
                }
                return res;
            }

            static bool equalsIgnoreCase(std::string a, std::string b) {
                std::string sa = toLower(a);
                std::string sb = toLower(b);
                return (sa == sb);
            }

        };


    } // xml namespace
} // gnilk

#endif

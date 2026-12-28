//
// Created by gnilk on 17.09.25.
//

#include <testinterface.h>

#include "FileWriter.h"
#include "XMLEncoder.h"
#include "XMLParser.h"

using namespace gnilk;

extern "C" int test_xmlencoder_simple(ITesting *t) {

    FileWriter::Ref fw = FileWriter::Create(stdout);
    XMLEncoder encoder(fw);

    encoder.PrettyPrint(true);
    encoder.BeginObject("Root");
    //encoder.WriteIntField("value", 32);
    encoder.EndObject();

    printf("\n");

    return kTR_Pass;
}
extern "C" int test_xmlencoder_simple_fields(ITesting *t) {
    FileWriter::Ref fw = FileWriter::Create(stdout);
    XMLEncoder encoder(fw);

    encoder.PrettyPrint(true);
    encoder.BeginObject("Root");
    encoder.WriteIntField("IntField", 32);
    encoder.WriteBoolField("BoolField", true);
    encoder.WriteTextField("TextField", "some text goes here");
    encoder.WriteFloatField("FloatField", 123.456);
    encoder.EndObject();

    printf("\n");

    return kTR_Pass;
}

extern "C" int test_xmlencoder_objwattrs(ITesting *t) {

    FileWriter::Ref fw = FileWriter::Create(stdout);
    XMLEncoder encoder(fw);

    encoder.PrettyPrint(true);
    //encoder.BeginObject("Root", {{"uid","123"}, {"type","mamma"}});
    encoder.BeginObject("Root", {{"intvalue",123}, {"floatvalue",1.3},{"string","wwefwef"}});
    //encoder.WriteIntField("value", 32);
    encoder.EndObject();

    printf("\n");

    return kTR_Pass;
}

extern "C" int test_xmlencoder_singleobj(ITesting *t) {

    FileWriter::Ref fw = FileWriter::Create(stdout);
    XMLEncoder encoder(fw);

    encoder.PrettyPrint(true);

    encoder.BeginObject("Root", {{"intvalue",123}, {"floatvalue",1.3},{"string","wwefwef"}});
    encoder.SingleObject("Point", {{"x-pos",10.0}, {"y-pos",20.0}});

    encoder.EndObject();

    printf("\n");

    return kTR_Pass;
}

extern "C" int test_xmlencoder_feature(ITesting *t) {

    FileWriter::Ref fw = FileWriter::Create(stdout);
    XMLEncoder encoder(fw);

    TR_ASSERT(t, encoder.IsFeatureSupported(IEncoder::kFeature::kSupportsAttributes));

    return kTR_Pass;
}

namespace {
    // Collects everything written in a string
    class TestStringSink : public BaseWriter {
    public:
        int32_t Write(const void *data, size_t nbytes) override {
            text.append(static_cast<const char *>(data), nbytes);
            return static_cast<int32_t>(nbytes);
        }
    public:
        std::string text;
    };
}

// Anything written must be the same when read back
extern "C" int test_xmlencoder_roundtrip(ITesting *t) {
    const std::string value = " <a href=\"x\">'&amp;' & ]]> \t\r\n\xC3\xA5 ";
    auto sink = std::make_shared<TestStringSink>();
    XMLEncoder encoder(sink);

    encoder.BeginObject("Root", {{"attr", value}});
    encoder.SingleObject("Single", {{"attr", value}});
    encoder.WriteTextField("Text", value);
    encoder.EndObject();

    auto doc = xml::XMLParser::Load(sink->text);
    TR_ASSERT(t, doc != nullptr);
    auto root = doc->GetRoot()->GetFirstChild("Root");
    TR_ASSERT(t, root != nullptr);
    TR_ASSERT(t, root->GetAttributeValue("attr", "") == value);
    TR_ASSERT(t, root->GetFirstChild("Single") != nullptr);
    TR_ASSERT(t, root->GetFirstChild("Single")->GetAttributeValue("attr", "") == value);
    TR_ASSERT(t, root->GetFirstChild("Text") != nullptr);
    TR_ASSERT(t, root->GetFirstChild("Text")->GetContent() == value);
    return kTR_Pass;
}

// Checks the output itself, the round trip alone can't tell if both sides have the same fault
extern "C" int test_xmlencoder_escape(ITesting *t) {
    auto sink = std::make_shared<TestStringSink>();
    XMLEncoder encoder(sink);
    encoder.SingleObject("S", {{"v", "&<>\""}});
    encoder.WriteTextField("T", "&<>\"");
    TR_ASSERT(t, sink->text == "<S v=\"&amp;&lt;&gt;&quot;\"/><T>&amp;&lt;&gt;&quot;</T>");
    return kTR_Pass;
}

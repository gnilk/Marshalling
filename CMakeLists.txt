cmake_minimum_required(VERSION 3.22)
project(encdec VERSION 0.1)
set(CMAKE_CXX_STANDARD 20)

option(MARSHALLING_BUILD_TESTS "Build the unit test library (requires testrunner)" ${PROJECT_IS_TOP_LEVEL})

# Everything needed for XML, nothing here can depend on INI or JSON
list(APPEND xml_src src/BufferedWriter.h)
list(APPEND xml_src src/DecoderHelpers.h)
list(APPEND xml_src src/FileReader.h)
list(APPEND xml_src src/FileWriter.h)
# interfaces
list(APPEND xml_src src/IDecoder.h)
list(APPEND xml_src src/IDeserializable.h)
list(APPEND xml_src src/IEncoder.h)
list(APPEND xml_src src/IReader.h)
list(APPEND xml_src src/ISerializable.h)
list(APPEND xml_src src/IUnmarshal.h)
list(APPEND xml_src src/IWriter.h)
list(APPEND xml_src src/PrintfAttribute.h)
list(APPEND xml_src src/StringReader.h)
list(APPEND xml_src src/StringWriter.cpp src/StringWriter.h)
list(APPEND xml_src src/XMLDecoder.cpp src/XMLDecoder.h)
list(APPEND xml_src src/XMLEncoder.cpp src/XMLEncoder.h)
list(APPEND xml_src src/XMLParser.cpp src/XMLParser.h)

list(APPEND encdec_src ${xml_src})
list(APPEND encdec_src src/IniDecoder.cpp src/IniDecoder.h)
list(APPEND encdec_src src/IniEncoder.cpp src/IniEncoder.h)
list(APPEND encdec_src src/IniParser.cpp src/IniParser.h)
list(APPEND encdec_src src/JSONDecoder.cpp src/JSONDecoder.h)
list(APPEND encdec_src src/JSONEncoder.cpp src/JSONEncoder.h)
list(APPEND encdec_src src/JSONParser.cpp src/JSONParser.h)

list(APPEND encdec_tst_src tests/test_filewriter.cpp)
list(APPEND encdec_tst_src tests/test_inidecoder.cpp)
list(APPEND encdec_tst_src tests/test_iniparser.cpp)
list(APPEND encdec_tst_src tests/test_iniunmarshal.cpp)
list(APPEND encdec_tst_src tests/test_jsondecoder.cpp)
list(APPEND encdec_tst_src tests/test_jsonencoder.cpp)
list(APPEND encdec_tst_src tests/test_jsonparser.cpp)
list(APPEND encdec_tst_src tests/test_jsonunmarshal.cpp)
list(APPEND encdec_tst_src tests/test_stringreader.cpp)
list(APPEND encdec_tst_src tests/test_xmldecoder.cpp)
list(APPEND encdec_tst_src tests/test_xmlencoder.cpp)
list(APPEND encdec_tst_src tests/test_xmlparser.cpp)
list(APPEND encdec_tst_src tests/test_xmlunmarshalling.cpp)

# Warnings and definitions are for building this library only - i.e. always PRIVATE, they must not leak to the consumer
set(gcc_like_cxx "$<COMPILE_LANG_AND_ID:CXX,ARMClang,AppleClang,Clang,GNU>")
function(marshalling_compile_settings target)
    target_compile_definitions(${target} PRIVATE $<$<CONFIG:Debug>:DEBUG>)
    target_compile_options(${target} PRIVATE
            "$<${gcc_like_cxx}:-Wall;-Wextra;-Wshadow;-Wno-unused-parameter;-Wno-unused-const-variable;-Wno-attributes>"
    )
    # The library might end up in a shared library
    set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
endfunction()

# Complete library
add_library(${PROJECT_NAME})
add_library(${PROJECT_NAME}::${PROJECT_NAME} ALIAS ${PROJECT_NAME})
target_sources(${PROJECT_NAME} PRIVATE ${encdec_src})
target_include_directories(${PROJECT_NAME} PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>)
target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_20)
marshalling_compile_settings(${PROJECT_NAME})

# XML only, use either this or the complete library
add_library(marshalling_xml)
add_library(marshalling::xml ALIAS marshalling_xml)
target_sources(marshalling_xml PRIVATE ${xml_src})
target_include_directories(marshalling_xml PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>)
target_compile_features(marshalling_xml PUBLIC cxx_std_17)
marshalling_compile_settings(marshalling_xml)

if (MARSHALLING_BUILD_TESTS)
    # testinterface.h is installed by the testrunner
    find_path(TESTRUNNER_INCLUDE_DIR testinterface.h REQUIRED)

    add_library(tst_${PROJECT_NAME} SHARED)
    target_sources(tst_${PROJECT_NAME} PRIVATE ${encdec_src} ${encdec_tst_src})
    target_include_directories(tst_${PROJECT_NAME} PRIVATE src ${TESTRUNNER_INCLUDE_DIR})
    marshalling_compile_settings(tst_${PROJECT_NAME})
    # Unit test src files removes a few more..
    target_compile_options(tst_${PROJECT_NAME} PRIVATE
            "$<${gcc_like_cxx}:-Wno-format;-Wno-sign-compare;-Wno-unused-function;-Wno-unused-variable;-Wno-missing-field-initializers>"
    )

    # Tests are executed from the build directory
    configure_file(tests/data/graphviz.svg data/graphviz.svg COPYONLY)
endif()

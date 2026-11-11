#include "unity.h"
#include "em_json_writer.h"

void TestEmptyObject()
{
    EmStringL json;
    EmJsonWriter writer(json);

    TEST_ASSERT_TRUE(writer.beginObject());
    TEST_ASSERT_TRUE(writer.end());

    TEST_ASSERT_EQUAL_STRING("{}", json.c_str());
}

void TestEmptyArray()
{
    EmStringL json;
    EmJsonWriter writer(json);

    TEST_ASSERT_TRUE(writer.beginArray());
    TEST_ASSERT_TRUE(writer.end());

    TEST_ASSERT_EQUAL_STRING("[]", json.c_str());
}

void TestObjectPrimitives()
{
    EmStringL json;
    EmJsonWriter writer(json);

    writer.beginObject();

    TEST_ASSERT_TRUE(writer.addInt("a", 1));
    TEST_ASSERT_TRUE(writer.addBool("b", true));
    TEST_ASSERT_TRUE(writer.addReal("c", 3.5));
    TEST_ASSERT_TRUE(writer.addString("d", "hello"));

    writer.finalize();

    TEST_ASSERT_EQUAL_STRING(
        "{\"a\":1,\"b\":true,\"c\":3.5,\"d\":\"hello\"}",
        json.c_str());
}

void TestNestedObject()
{
    EmStringL json;
    EmJsonWriter writer(json);

    writer.beginObject();

    writer.beginObject("cfg");
    writer.addInt("id", 7);
    writer.end();

    writer.addBool("valid", true);

    writer.finalize();

    TEST_ASSERT_EQUAL_STRING(
        "{\"cfg\":{\"id\":7},\"valid\":true}",
        json.c_str());
}

void TestNestedArray()
{
    EmStringL json;
    EmJsonWriter writer(json);

    writer.beginObject();

    writer.beginArray("values");
    writer.addInt(1);
    writer.addInt(2);
    writer.addInt(3);
    writer.end();

    writer.finalize();

    TEST_ASSERT_EQUAL_STRING(
        "{\"values\":[1,2,3]}",
        json.c_str());
}

void TestArrayOfObjects()
{
    EmStringL json;
    EmJsonWriter writer(json);

    writer.beginArray();

    writer.beginObject();
    writer.addInt("id", 1);
    writer.end();

    writer.beginObject();
    writer.addInt("id", 2);
    writer.end();

    writer.finalize();

    TEST_ASSERT_EQUAL_STRING(
        "[{\"id\":1},{\"id\":2}]",
        json.c_str());
}

void TestDeepNesting()
{
    EmStringL json;
    EmJsonWriter writer(json);

    writer.beginObject();

    writer.beginArray("nodes");

    writer.beginObject();
    writer.addInt("id", 1);
    writer.end();

    writer.beginObject();
    writer.addInt("id", 2);
    writer.end();

    writer.end();

    writer.addBool("valid", true);

    writer.finalize();

    TEST_ASSERT_EQUAL_STRING(
        "{\"nodes\":[{\"id\":1},{\"id\":2}],\"valid\":true}",
        json.c_str());
}

void TestRootPrimitive()
{
    EmStringL json;
    EmJsonWriter writer(json);

    TEST_ASSERT_TRUE(writer.addInt(123));

    TEST_ASSERT_EQUAL_STRING("123", json.c_str());
}

void TestRootPrimitiveStopsDocument()
{
    EmStringL json;
    EmJsonWriter writer(json);

    TEST_ASSERT_TRUE(writer.addInt(123));

    TEST_ASSERT_FALSE(writer.addInt(456));
    TEST_ASSERT_FALSE(writer.beginObject());
    TEST_ASSERT_FALSE(writer.beginArray());

    TEST_ASSERT_EQUAL_STRING("123", json.c_str());
}

void TestClosedRootObjectStopsDocument()
{
    EmStringL json;
    EmJsonWriter writer(json);

    writer.beginObject();
    writer.addInt("id", 1);
    writer.end();

    TEST_ASSERT_FALSE(writer.addInt(5));
    TEST_ASSERT_FALSE(writer.beginObject());

    TEST_ASSERT_EQUAL_STRING(
        "{\"id\":1}",
        json.c_str());
}

void TestMixedPrimitiveArray()
{
    EmStringL json;
    EmJsonWriter writer(json);

    writer.beginObject();

    TEST_ASSERT_TRUE(
        writer.addPrimitiveArray(
            "items",
            123,
            true,
            3.14,
            "hello",
            nullptr));

    writer.finalize();

    TEST_ASSERT_EQUAL_STRING(
        "{\"items\":[123,true,3.1400,\"hello\",null]}",
        json.c_str());
}

void TestEmptyPrimitiveArray()
{
    EmStringL json;
    EmJsonWriter writer(json);

    writer.beginObject();

    TEST_ASSERT_TRUE(
        writer.addPrimitiveArray("items"));

    writer.finalize();

    TEST_ASSERT_EQUAL_STRING(
        "{\"items\":[]}",
        json.c_str());
}

void TestStringArrayDiscardEmpty()
{
    EmStringL json;
    EmJsonWriter writer(json);

    writer.beginObject();

    TEST_ASSERT_TRUE(
        writer.addStringArray(
            true,
            "values",
            "one",
            "",
            nullptr,
            "two"));

    writer.finalize();

    TEST_ASSERT_EQUAL_STRING(
        "{\"values\":[\"one\",\"two\"]}",
        json.c_str());
}

void TestIntegralVariants()
{
    EmStringL json;
    EmJsonWriter writer(json);

    writer.beginArray();

    writer.addInt(int8_t(-1));
    writer.addInt(uint8_t(2));
    writer.addInt(int16_t(-3));
    writer.addInt(uint16_t(4));
    writer.addInt(int32_t(-5));
    writer.addInt(uint32_t(6));
    writer.addInt(int64_t(-7));
    writer.addInt(uint64_t(8));

    writer.finalize();

    TEST_ASSERT_EQUAL_STRING(
        "[-1,2,-3,4,-5,6,-7,8]",
        json.c_str());
}

void TestMaxNestingLevel()
{
    EmStringL json;
    EmJsonWriter writer(json);

    for (uint32_t i = 0; i < MaxNestedLevels; ++i) {
        TEST_ASSERT_TRUE(writer.beginArray());
    }

    TEST_ASSERT_FALSE(writer.beginArray());

    writer.finalize();
}

void run_json_writer_tests() {
    RUN_TEST(TestEmptyObject);
    RUN_TEST(TestEmptyArray);
    RUN_TEST(TestObjectPrimitives);
    RUN_TEST(TestNestedObject);
    RUN_TEST(TestNestedArray);
    RUN_TEST(TestArrayOfObjects);
    RUN_TEST(TestDeepNesting);
    RUN_TEST(TestRootPrimitive);
    RUN_TEST(TestRootPrimitiveStopsDocument);
    RUN_TEST(TestClosedRootObjectStopsDocument);
    RUN_TEST(TestMixedPrimitiveArray);
    RUN_TEST(TestEmptyPrimitiveArray);
    RUN_TEST(TestStringArrayDiscardEmpty);
    RUN_TEST(TestIntegralVariants);
    RUN_TEST(TestMaxNestingLevel);
}

void setUp(void) {}
void tearDown(void) {}

// In your main test file (e.g., using PlatformIO):
/*
#include <Arduino.h>
#include <unity.h>

// Forward declaration
void run_json_writer_tests();

void setup() {
    // Wait for >2 secs for the board to stabilize
    delay(2000);

    UNITY_BEGIN();
    run_json_writer_tests();
    UNITY_END();
}

void loop() {
    // Nothing to do here
}
*/
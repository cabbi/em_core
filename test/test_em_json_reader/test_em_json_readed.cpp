#include "unity.h"
#include "em_json_reader.h"

void test_json_primitives()
{
    const char* json =
        "{"
        "\"int\":123,"
        "\"float\":12.5,"
        "\"trueVal\":true,"
        "\"falseVal\":false,"
        "\"text\":\"hello\""
        "}";

    EmJsonReader reader(json);

    int32_t ivalue;
    float fvalue;
    bool bvalue;
    char text[16];

    TEST_ASSERT_TRUE(
        reader.getInt("int", ivalue));

    TEST_ASSERT_EQUAL(
        123,
        ivalue);

    TEST_ASSERT_TRUE(
        reader.getFloat("float", fvalue));

    TEST_ASSERT_FLOAT_WITHIN(
        0.0001f,
        12.5f,
        fvalue);

    TEST_ASSERT_TRUE(
        reader.getBool("trueVal", bvalue));

    TEST_ASSERT_TRUE(bvalue);

    TEST_ASSERT_TRUE(
        reader.getBool("falseVal", bvalue));

    TEST_ASSERT_FALSE(bvalue);

    TEST_ASSERT_TRUE(
        reader.getString(
            "text",
            text,
            sizeof(text)));

    TEST_ASSERT_EQUAL_STRING(
        "hello",
        text);
}

void test_nested_object()
{
    const char* json =
        "{"
        "\"device\":{"
            "\"id\":42"
        "}"
        "}";

    EmJsonReader reader(json);

    EmJsonInnerObj objectScope;

    TEST_ASSERT_TRUE(
        reader.getNestedObject(
            "device",
            objectScope));

    int32_t id;

    TEST_ASSERT_TRUE(
        reader.getInt(
            "id",
            id,
            objectScope));

    TEST_ASSERT_EQUAL(
        42,
        id);
}

void test_int_array()
{
    const char* json =
        "{"
        "\"numbers\":[1,2,3]"
        "}";

    EmJsonReader reader(json);

    EmJsonInnerObj arrayScope;

    TEST_ASSERT_TRUE(
        reader.getNestedArray(
            "numbers",
            arrayScope));

    int32_t values[3];

    size_t count =
        reader.getIntArray(
            values,
            3,
            arrayScope);

    TEST_ASSERT_EQUAL(
        3,
        count);

    TEST_ASSERT_EQUAL(1, values[0]);
    TEST_ASSERT_EQUAL(2, values[1]);
    TEST_ASSERT_EQUAL(3, values[2]);
}

void test_escaped_quotes()
{
    const char* json =
        "{"
        "\"msg\":\"hello \\\"world\\\"\""
        "}";

    EmJsonReader reader(json);

    char text[64];

    TEST_ASSERT_TRUE(
        reader.getString(
            "msg",
            text,
            sizeof(text)));

    // Escape sequences are decoded
    TEST_ASSERT_EQUAL_STRING(
        "hello \"world\"",
        text);
}

void test_root_key_precedence()
{
    const char* json =
        "{"
        "\"nested\":{"
            "\"name\":\"wrong\""
        "},"
        "\"name\":\"correct\""
        "}";

    EmJsonReader reader(json);

    char text[32];

    TEST_ASSERT_TRUE(
        reader.getString(
            "name",
            text,
            sizeof(text)));

    TEST_ASSERT_EQUAL_STRING(
        "correct",
        text);
}

void test_braces_inside_string()
{
    const char* json =
        "{"
        "\"obj\":{"
            "\"text\":\"hello } world\""
        "}"
        "}";

    EmJsonReader reader(json);

    EmJsonInnerObj objectScope;

    TEST_ASSERT_TRUE(
        reader.getNestedObject(
            "obj",
            objectScope));

    char text[32];

    TEST_ASSERT_TRUE(
        reader.getString(
            "text",
            text,
            sizeof(text),
            objectScope));

    TEST_ASSERT_EQUAL_STRING(
        "hello } world",
        text);
}

void test_timestamp_type()
{
    const char* json =
        "{"
        "\"ts\":\"2026-11-12T10:20:30\""
        "}";

    EmJsonReader reader(json);

    TEST_ASSERT_EQUAL(
        static_cast<int>(EmJsonValueType::Timestamp),
        static_cast<int>(
            reader.getValueType("ts")));
}

void test_epoch_1970()
{
    const char* json =
        "{"
        "\"ts\":\"1970-01-01T00:00:00\""
        "}";

    EmJsonReader reader(json);

    EmEpoch epoch;

    TEST_ASSERT_TRUE(
        reader.getEpoch(
            "ts",
            epoch));

    TEST_ASSERT_EQUAL_UINT32(
        0,
        epoch.value);
}

void test_string_truncation()
{
    const char* json =
        "{"
        "\"text\":\"ABCDEFGH\""
        "}";

    EmJsonReader reader(json);

    char text[5];

    TEST_ASSERT_TRUE(
        reader.getString(
            "text",
            text,
            sizeof(text)));

    TEST_ASSERT_EQUAL_STRING(
        "ABCD",
        text);
}

void runEmJsonReaderTests()
{
    RUN_TEST(test_json_primitives);
    RUN_TEST(test_nested_object);
    RUN_TEST(test_int_array);
    RUN_TEST(test_escaped_quotes);
    RUN_TEST(test_root_key_precedence);
    RUN_TEST(test_braces_inside_string);
    RUN_TEST(test_timestamp_type);
    RUN_TEST(test_epoch_1970);
    RUN_TEST(test_string_truncation);
}
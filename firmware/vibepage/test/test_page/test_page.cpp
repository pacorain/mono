// Host-side tests for the pure page logic. Run with: pio test -e native

#include <string.h>
#include <unity.h>

#include "page.h"

static const uint8_t *bytes(const char *s) { return (const uint8_t *)s; }

void setUp() {}
void tearDown() {}

static void test_hash_is_fnv1a()
{
    // Known FNV-1a 32-bit vectors.
    TEST_ASSERT_EQUAL_HEX32(0x811c9dc5, page_hash(bytes(""), 0));
    TEST_ASSERT_EQUAL_HEX32(0xe40c292c, page_hash(bytes("a"), 1));
    TEST_ASSERT_EQUAL_HEX32(0xbf9cf968, page_hash(bytes("foobar"), 6));
}

static void test_parse_splits_subject_and_body()
{
    const char *p = "[FIRING] db latency\r\nline one\nline two\n\n";
    PageItem page;
    page_parse(page, 0x1234abcd, bytes(p), strlen(p), 42);

    TEST_ASSERT_TRUE(page.valid);
    TEST_ASSERT_FALSE(page.acked);
    TEST_ASSERT_EQUAL_STRING("1234abcd", page.id);
    TEST_ASSERT_EQUAL_STRING("[FIRING] db latency", page.subject);
    TEST_ASSERT_EQUAL_STRING("line one\nline two", page.body);
    TEST_ASSERT_EQUAL_UINT32(42, page.received_ms);
}

static void test_parse_subject_only_and_empty_subject()
{
    PageItem page;
    page_parse(page, 1, bytes("just a subject"), 14, 0);
    TEST_ASSERT_EQUAL_STRING("just a subject", page.subject);
    TEST_ASSERT_EQUAL_STRING("", page.body);

    page_parse(page, 2, bytes("\nbody only"), 10, 0);
    TEST_ASSERT_EQUAL_STRING("(no subject)", page.subject);
    TEST_ASSERT_EQUAL_STRING("body only", page.body);
}

static void test_parse_truncates_without_overrun()
{
    static char payload[PAGE_SUBJECT_MAX + PAGE_BODY_MAX + 64];
    memset(payload, 'S', PAGE_SUBJECT_MAX + 10);
    payload[PAGE_SUBJECT_MAX + 10] = '\n';
    memset(payload + PAGE_SUBJECT_MAX + 11, 'B', PAGE_BODY_MAX + 20);
    size_t len = PAGE_SUBJECT_MAX + 11 + PAGE_BODY_MAX + 20;

    PageItem page;
    page_parse(page, 3, bytes(payload), len, 0);
    TEST_ASSERT_EQUAL_size_t(PAGE_SUBJECT_MAX - 1, strlen(page.subject));
    TEST_ASSERT_EQUAL_size_t(PAGE_BODY_MAX - 1, strlen(page.body));
}

static void test_classify()
{
    // Never seen: alert.
    PageClass c = page_classify(0xaa, 0x00, 0x00);
    TEST_ASSERT_TRUE(c.is_new);
    TEST_ASSERT_FALSE(c.already_acked);

    // Retained replay of the page we last alerted on, not yet acked: quiet.
    c = page_classify(0xaa, 0xaa, 0x00);
    TEST_ASSERT_FALSE(c.is_new);
    TEST_ASSERT_FALSE(c.already_acked);

    // Replay after it was acked: quiet and shown as acknowledged.
    c = page_classify(0xaa, 0xaa, 0xaa);
    TEST_ASSERT_FALSE(c.is_new);
    TEST_ASSERT_TRUE(c.already_acked);

    // A byte-identical repeat of an acked page, even after another page:
    // treated as already acked (the known content-hash limitation).
    c = page_classify(0xaa, 0xbb, 0xaa);
    TEST_ASSERT_FALSE(c.is_new);
    TEST_ASSERT_TRUE(c.already_acked);
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_hash_is_fnv1a);
    RUN_TEST(test_parse_splits_subject_and_body);
    RUN_TEST(test_parse_subject_only_and_empty_subject);
    RUN_TEST(test_parse_truncates_without_overrun);
    RUN_TEST(test_classify);
    return UNITY_END();
}

// Host-side tests for who gets the screen. Run with: pio test -e native

#include <string.h>
#include <unity.h>

#include "router.h"

void setUp() {}
void tearDown() {}

static void test_route_rules()
{
    // A page always takes over.
    TEST_ASSERT_EQUAL(ROUTE_TAKEOVER, route_notice(NOTICE_PAGE, false));
    TEST_ASSERT_EQUAL(ROUTE_TAKEOVER, route_notice(NOTICE_PAGE, true));
    // The timer end takes over, unless a page is still unacked.
    TEST_ASSERT_EQUAL(ROUTE_TAKEOVER, route_notice(NOTICE_TIMER_END, false));
    TEST_ASSERT_EQUAL(ROUTE_BANNER,   route_notice(NOTICE_TIMER_END, true));
    // Mesh DMs and smart home notices are banners.
    TEST_ASSERT_EQUAL(ROUTE_BANNER, route_notice(NOTICE_MESH_MESSAGE, false));
    TEST_ASSERT_EQUAL(ROUTE_BANNER, route_notice(NOTICE_SMART_HOME, false));

    TEST_ASSERT_EQUAL(APP_PAGER,      notice_app(NOTICE_PAGE));
    TEST_ASSERT_EQUAL(APP_TIMER,      notice_app(NOTICE_TIMER_END));
    TEST_ASSERT_EQUAL(APP_MESH,       notice_app(NOTICE_MESH_MESSAGE));
    TEST_ASSERT_EQUAL(APP_SMART_HOME, notice_app(NOTICE_SMART_HOME));
}

static void test_page_returns_to_draft()
{
    Navigator nav;
    nav.go(APP_MESH);                 // typing a MeshCore message
    nav.takeover(APP_PAGER);          // page arrives
    TEST_ASSERT_EQUAL(APP_PAGER, nav.foreground());
    TEST_ASSERT_EQUAL(APP_MESH, nav.finish(APP_PAGER));   // ack -> back to draft
    TEST_ASSERT_EQUAL(0, nav.pending_returns());
}

static void test_nested_takeovers_unwind_in_order()
{
    Navigator nav;
    nav.go(APP_MESH);
    nav.takeover(APP_TIMER);          // pomodoro ends
    nav.takeover(APP_PAGER);          // then a page on top
    TEST_ASSERT_EQUAL(APP_TIMER, nav.finish(APP_PAGER));
    TEST_ASSERT_EQUAL(APP_MESH,  nav.finish(APP_TIMER));
}

static void test_takeover_of_front_app_is_noop()
{
    Navigator nav;
    nav.go(APP_PAGER);
    nav.takeover(APP_PAGER);          // second page while already on the pager
    TEST_ASSERT_EQUAL(0, nav.pending_returns());
    TEST_ASSERT_EQUAL(APP_PAGER, nav.finish(APP_PAGER));   // stays put
}

static void test_choosing_an_app_forgets_returns()
{
    Navigator nav;
    nav.go(APP_MESH);
    nav.takeover(APP_PAGER);
    nav.go(APP_HOME_SCREEN);          // you jumped away yourself
    TEST_ASSERT_EQUAL(0, nav.pending_returns());
    TEST_ASSERT_EQUAL(APP_HOME_SCREEN, nav.finish(APP_PAGER));
}

static void test_finish_from_wrong_app_is_ignored()
{
    Navigator nav;
    nav.go(APP_MESH);
    nav.takeover(APP_PAGER);
    TEST_ASSERT_EQUAL(APP_PAGER, nav.finish(APP_TIMER));  // timer isn't in front
    TEST_ASSERT_EQUAL(1, nav.pending_returns());
}

static void test_deep_nesting_drops_oldest()
{
    Navigator nav;
    nav.go(APP_HOME_SCREEN);
    AppId seq[] = {APP_MESH, APP_TIMER, APP_SMART_HOME, APP_PAGER, APP_MESH};
    for (AppId a : seq) nav.takeover(a);
    TEST_ASSERT_EQUAL(Navigator::DEPTH, nav.pending_returns());
    TEST_ASSERT_EQUAL(APP_PAGER, nav.finish(APP_MESH));
}

static void test_banner_queue()
{
    BannerQueue q;
    TEST_ASSERT_NULL(q.newest());
    q.push(APP_MESH, 1, "DM from KD9ABC");
    q.push(APP_SMART_HOME, 2, "Garage door open");
    TEST_ASSERT_EQUAL(APP_SMART_HOME, q.newest()->app);

    Banner b;
    TEST_ASSERT_TRUE(q.pop(b));
    TEST_ASSERT_EQUAL_STRING("Garage door open", b.text);
    TEST_ASSERT_EQUAL(APP_MESH, q.newest()->app);

    // Full queue drops the oldest.
    for (uint32_t i = 10; i < 10 + BannerQueue::CAPACITY; i++) q.push(APP_MESH, i, "x");
    TEST_ASSERT_EQUAL(BannerQueue::CAPACITY, q.size());
    TEST_ASSERT_EQUAL_UINT32(10 + BannerQueue::CAPACITY - 1, q.newest()->id);

    q.push(APP_SMART_HOME, 99, "lights");
    q.clear_app(APP_MESH);
    TEST_ASSERT_EQUAL(1, q.size());
    TEST_ASSERT_EQUAL_UINT32(99, q.newest()->id);

    // Long text is truncated, not overrun.
    char longtext[200];
    memset(longtext, 'a', sizeof(longtext) - 1);
    longtext[sizeof(longtext) - 1] = '\0';
    q.push(APP_MESH, 5, longtext);
    TEST_ASSERT_EQUAL(sizeof(b.text) - 1, strlen(q.newest()->text));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_route_rules);
    RUN_TEST(test_page_returns_to_draft);
    RUN_TEST(test_nested_takeovers_unwind_in_order);
    RUN_TEST(test_takeover_of_front_app_is_noop);
    RUN_TEST(test_choosing_an_app_forgets_returns);
    RUN_TEST(test_finish_from_wrong_app_is_ignored);
    RUN_TEST(test_deep_nesting_drops_oldest);
    RUN_TEST(test_banner_queue);
    return UNITY_END();
}

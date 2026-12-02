#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "turntable_state.h"

static void assert_frame(const turntable_state_t *s, turntable_clip_t clip, unsigned frame) {
    assert(s->clip == clip && s->frame == frame && s->phase < 1000);
    assert(turntable_state_animating(s));
    assert(turntable_state_backlight(s, s->last_tick_ms) == 75);
}

static uint32_t start_at(turntable_state_t *s, unsigned frame, uint32_t start) {
    turntable_state_init(s, start);
    uint32_t now = start + (frame * 1000 + TURNTABLE_FPS - 1) / TURNTABLE_FPS;
    turntable_state_tick(s, now);
    assert_frame(s, TURNTABLE_WAVE, frame);
    return now;
}

static void click(turntable_state_t *s, bsp_btn_t key, uint32_t now) {
    turntable_state_button(s, key, BSP_BTN_PRESS, now);
    turntable_state_button(s, key, BSP_BTN_RELEASE, now);
    turntable_state_button(s, key, BSP_BTN_CLICK, now);
    turntable_state_button(s, key, BSP_BTN_END, now);
}

static void open_page(turntable_state_t *s, turntable_page_t page, uint32_t start) {
    turntable_state_startup(s, start);
    if (page == TURNTABLE_PAGE_CONTACT) {
        click(s, BSP_BTN_OK, start);
    } else if (page == TURNTABLE_PAGE_ROBOT) {
        click(s, BSP_BTN_DOWN, start);
    }
    assert(s->page == page);
}

static void test_startup_and_wave_timing(void) {
    turntable_state_t s;
    const uint32_t start = UINT32_MAX - 400;
    turntable_state_startup(&s, start);
    turntable_state_tick(&s, start + 600);
    assert(s.intro_ms == TURNTABLE_INTRO_MS - 600 && s.frame == 0 && s.phase == 0);
    turntable_state_tick(&s, start + TURNTABLE_INTRO_MS + 250);
    assert(s.intro_ms == 0 && s.page == TURNTABLE_PAGE_PROFILE && !turntable_state_animating(&s));

    turntable_state_startup(&s, start);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, start + 170);
    assert(s.intro_ms == 0 && s.page == TURNTABLE_PAGE_PROFILE);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_CLICK, start + 220);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_END, start + 220);
    turntable_state_tick(&s, start + 220 + TURNTABLE_HEART_STEP_MS);
    assert_frame(&s, TURNTABLE_HEART, 1);

    turntable_state_init(&s, start);
    turntable_state_tick(&s, start + 83);
    assert_frame(&s, TURNTABLE_WAVE, 0);
    turntable_state_tick(&s, start + 84);
    assert_frame(&s, TURNTABLE_WAVE, 1);
    const uint32_t loop_ms = TURNTABLE_FRAME_COUNT * 1000u / TURNTABLE_FPS;
    turntable_state_tick(&s, start + loop_ms);
    assert_frame(&s, TURNTABLE_WAVE, 0);
    turntable_state_tick(&s, start + loop_ms * 12 + 1500);
    assert_frame(&s, TURNTABLE_WAVE, 18);
}

static void test_page_actions(turntable_page_t page) {
    turntable_state_t s;
    open_page(&s, page, 0);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, 100);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_END, 130);
    assert(s.page == page && s.action == TURNTABLE_ORBIT && s.game_status == TURNTABLE_GAME_IDLE);
    click(&s, BSP_BTN_OK, 200);
    assert(s.page == (page == TURNTABLE_PAGE_PROFILE ? TURNTABLE_PAGE_CONTACT : TURNTABLE_PAGE_PROFILE));

    open_page(&s, page, 0);
    click(&s, BSP_BTN_UP, 0);
    assert(s.page == TURNTABLE_PAGE_ROBOT && s.action == TURNTABLE_PERFORM_HEART);
    click(&s, BSP_BTN_UP, 3 * TURNTABLE_HEART_STEP_MS);
    assert_frame(&s, TURNTABLE_HEART, 3);

    open_page(&s, page, 0);
    click(&s, BSP_BTN_DOWN, 0);
    assert_frame(&s, TURNTABLE_WAVE, 0);
    click(&s, BSP_BTN_DOWN, 1250);
    assert(s.page == TURNTABLE_PAGE_ROBOT && s.action == TURNTABLE_ORBIT);
    assert_frame(&s, TURNTABLE_WAVE, 15);

    open_page(&s, page, 0);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, 0);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, 110);
    assert(s.page == page && s.action == TURNTABLE_ORBIT && s.game_status == TURNTABLE_GAME_IDLE);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_DOUBLE, 170);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_END, 170);
    assert(s.page == page && s.action == TURNTABLE_ORBIT && s.game_status == TURNTABLE_GAME_OPENING);
    s.game_status = TURNTABLE_GAME_UNAVAILABLE;
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, 300);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, 410);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_DOUBLE, 450);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_END, 450);
    assert(s.game_status == TURNTABLE_GAME_OPENING && s.page == page);
    s.game_status = TURNTABLE_GAME_UNAVAILABLE;
    click(&s, BSP_BTN_OK, 550);
    assert(s.game_status == TURNTABLE_GAME_IDLE);
}

static void test_wake(turntable_page_t page, uint32_t idle_ms, unsigned brightness,
                      bsp_btn_t key, bsp_btn_ev_t event) {
    const uint32_t start = UINT32_MAX - 400;
    const uint32_t wake = start + idle_ms;
    turntable_state_t s;
    open_page(&s, page, start);
    turntable_state_tick(&s, wake);
    assert(turntable_state_backlight(&s, wake) == brightness);
    turntable_state_button(&s, key, BSP_BTN_PRESS, wake);
    if (event == BSP_BTN_DOUBLE) {
        turntable_state_button(&s, key, BSP_BTN_RELEASE, wake + 40);
        turntable_state_button(&s, key, BSP_BTN_PRESS, wake + 100);
    }
    if (event != BSP_BTN_LONG) turntable_state_button(&s, key, BSP_BTN_RELEASE, wake + 140);
    turntable_state_button(&s, key, event, wake + 200);
    if (event == BSP_BTN_LONG) turntable_state_button(&s, key, BSP_BTN_RELEASE, wake + 210);
    turntable_state_button(&s, key, BSP_BTN_END, wake + 220);
    assert(s.page == page && s.game_status == TURNTABLE_GAME_IDLE);
    assert(turntable_state_backlight(&s, wake + 220) == 75);
    click(&s, BSP_BTN_UP, wake + 500);
    assert(s.page == TURNTABLE_PAGE_ROBOT && s.action == TURNTABLE_PERFORM_HEART);
}

static void test_interleaved_double(void) {
    turntable_state_t s;
    open_page(&s, TURNTABLE_PAGE_PROFILE, 0);
    // The physical driver classifies taps separately for each button.
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, 10);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_RELEASE, 35);
    turntable_state_button(&s, BSP_BTN_DOWN, BSP_BTN_PRESS, 65);
    turntable_state_button(&s, BSP_BTN_DOWN, BSP_BTN_RELEASE, 90);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, 100);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_RELEASE, 130);
    turntable_state_button(&s, BSP_BTN_DOWN, BSP_BTN_CLICK, 260);
    turntable_state_button(&s, BSP_BTN_DOWN, BSP_BTN_END, 260);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_DOUBLE, 300);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_END, 300);
    assert(s.page == TURNTABLE_PAGE_ROBOT && s.action == TURNTABLE_ORBIT);
    assert(s.game_status == TURNTABLE_GAME_IDLE);

    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, 480);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_RELEASE, 520);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, 560);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_RELEASE, 610);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_DOUBLE, 750);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_END, 750);
    assert(s.game_status == TURNTABLE_GAME_OPENING);
}

static void test_wake_end_ownership(void) {
    turntable_state_t s;
    uint32_t wake = TURNTABLE_OFF_AFTER_MS;
    open_page(&s, TURNTABLE_PAGE_CONTACT, 0);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, wake);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_RELEASE, wake + 40);
    turntable_state_button(&s, BSP_BTN_OK, BSP_BTN_END, wake + 60);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_CLICK, wake + 200);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_END, wake + 200);
    assert(s.page == TURNTABLE_PAGE_CONTACT);
    click(&s, BSP_BTN_UP, wake + 500);
    assert(s.page == TURNTABLE_PAGE_ROBOT && s.action == TURNTABLE_PERFORM_HEART);

    // The driver reports three taps using PRESS events and a final END.
    open_page(&s, TURNTABLE_PAGE_PROFILE, 0);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, wake);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_RELEASE, wake + 40);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, wake + 80);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_RELEASE, wake + 120);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, wake + 160);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_RELEASE, wake + 200);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_END, wake + 350);
    assert(s.page == TURNTABLE_PAGE_PROFILE && s.game_status == TURNTABLE_GAME_IDLE);
    click(&s, BSP_BTN_OK, wake + 600);
    assert(s.page == TURNTABLE_PAGE_CONTACT);
}

static void test_heart(unsigned origin) {
    turntable_state_t s;
    const uint32_t now = start_at(&s, origin, UINT32_MAX - 2000);
    const unsigned steps = origin < TURNTABLE_FRAME_COUNT / 2 ? origin : TURNTABLE_FRAME_COUNT - origin;
    const bool near = steps <= TURNTABLE_NEAR_FRONT_FRAMES;
    const unsigned turn = near ? steps * TURNTABLE_TURN_STEP_MS : TURNTABLE_DISSOLVE_MS;
    click(&s, BSP_BTN_UP, now);
    if (near) {
        for (unsigned i = 0; i < steps; ++i) {
            turntable_state_tick(&s, now + i * TURNTABLE_TURN_STEP_MS);
            assert_frame(&s, TURNTABLE_WAVE, origin < TURNTABLE_FRAME_COUNT / 2 ? origin - i : (origin + i) % TURNTABLE_FRAME_COUNT);
            assert(turntable_state_overlay_opacity(&s) == 0);
        }
    } else {
        assert_frame(&s, TURNTABLE_WAVE, origin);
        uint8_t previous = 255;
        for (unsigned i = 1; i < turn; ++i) {
            turntable_state_tick(&s, now + i);
            assert_frame(&s, TURNTABLE_WAVE, 0);
            const uint8_t opacity = turntable_state_overlay_opacity(&s);
            assert(opacity <= previous && s.origin == origin);
            if (i == turn / 2) assert(opacity >= 126 && opacity <= 129);
            previous = opacity;
        }
        assert(previous == 0);
    }
    for (unsigned i = 0; i < TURNTABLE_HEART_FRAME_COUNT; ++i) {
        turntable_state_tick(&s, now + turn + i * TURNTABLE_HEART_STEP_MS);
        assert_frame(&s, TURNTABLE_HEART, i);
        assert(s.pulse_frame == 0);
    }
    const unsigned top = TURNTABLE_HEART_FRAME_COUNT - 1;
    const unsigned hold_start = turn + top * TURNTABLE_HEART_STEP_MS;
    const unsigned hold_end = hold_start + TURNTABLE_HEART_HOLD_MS;
    for (unsigned i = 0; i < TURNTABLE_PULSE_FRAME_COUNT; ++i) {
        const uint32_t t = now + hold_start + i * TURNTABLE_PULSE_STEP_MS;
        turntable_state_tick(&s, t);
        if (i == 2) {
            click(&s, BSP_BTN_UP, t);
            turntable_state_tick(&s, t + 20);
        }
        assert_frame(&s, TURNTABLE_HEART, top);
        assert(s.pulse_frame == i);
        turntable_state_tick(&s, t + TURNTABLE_PULSE_STEP_MS - 1);
        assert(s.pulse_frame == i);
    }
    turntable_state_tick(&s, now + hold_end - 1);
    assert_frame(&s, TURNTABLE_HEART, top);
    for (unsigned i = 0; i < top; ++i) {
        turntable_state_tick(&s, now + hold_end + i * TURNTABLE_HEART_STEP_MS);
        assert_frame(&s, TURNTABLE_HEART, top - i);
        assert(s.pulse_frame == 0);
    }
    const unsigned hands_down = hold_end + top * TURNTABLE_HEART_STEP_MS;
    turntable_state_tick(&s, now + hands_down);
    assert(s.clip == TURNTABLE_WAVE && s.frame == 0);
    turntable_state_tick(&s, now + hands_down + 1000);
    assert_frame(&s, TURNTABLE_WAVE, TURNTABLE_FPS);
    assert(s.action == TURNTABLE_ORBIT);
}

static void test_wave_interrupts_heart(void) {
    turntable_state_t s;
    const uint32_t start = UINT32_MAX - 500;
    uint32_t now = start_at(&s, 0, start);
    click(&s, BSP_BTN_UP, now);
    now += 850;
    click(&s, BSP_BTN_DOWN, now);
    assert_frame(&s, TURNTABLE_HEART, 17);
    click(&s, BSP_BTN_DOWN, now + TURNTABLE_HEART_STEP_MS);
    assert_frame(&s, TURNTABLE_HEART, 16);
    turntable_state_tick(&s, now + 17 * TURNTABLE_HEART_STEP_MS + 1000);
    assert(s.action == TURNTABLE_ORBIT);
    assert_frame(&s, TURNTABLE_WAVE, TURNTABLE_FPS);

    now = start_at(&s, 37, start);
    click(&s, BSP_BTN_UP, now);
    now += 90;
    turntable_state_tick(&s, now);
    const uint16_t remaining = s.dissolve_ms;
    assert(remaining > 0 && remaining < TURNTABLE_DISSOLVE_MS);
    click(&s, BSP_BTN_DOWN, now);
    assert(s.dissolve_ms == remaining && s.origin == 37);
    turntable_state_tick(&s, now + remaining);
    assert_frame(&s, TURNTABLE_WAVE, 0);
    assert(s.action == TURNTABLE_ORBIT && s.dissolve_ms == 0);

    click(&s, BSP_BTN_UP, s.last_tick_ms);
    turntable_state_tick(&s, s.last_tick_ms + UINT32_MAX);
    assert(s.action == TURNTABLE_ORBIT && s.frame < TURNTABLE_FRAME_COUNT);
}

static void test_wave_interrupts_pulse(void) {
    turntable_state_t s;
    const unsigned top = TURNTABLE_HEART_FRAME_COUNT - 1;
    uint32_t now = start_at(&s, 0, UINT32_MAX - 500);
    click(&s, BSP_BTN_UP, now);
    now += top * TURNTABLE_HEART_STEP_MS + 5 * TURNTABLE_PULSE_STEP_MS;
    click(&s, BSP_BTN_DOWN, now);
    assert_frame(&s, TURNTABLE_HEART, top);
    assert(s.pulse_frame == 5 && turntable_state_pulse_opacity(&s) == 255);
    turntable_state_tick(&s, now + TURNTABLE_PULSE_RELEASE_MS / 2);
    assert(s.pulse_frame == 5 && turntable_state_pulse_opacity(&s) == 127);
    turntable_state_tick(&s, now + TURNTABLE_PULSE_RELEASE_MS);
    assert(s.pulse_frame == 0 && turntable_state_pulse_opacity(&s) == 0);
    turntable_state_tick(&s, now + TURNTABLE_PULSE_RELEASE_MS + TURNTABLE_HEART_STEP_MS);
    assert_frame(&s, TURNTABLE_HEART, top - 1);
    turntable_state_tick(&s, now + TURNTABLE_PULSE_RELEASE_MS + top * TURNTABLE_HEART_STEP_MS);
    assert_frame(&s, TURNTABLE_WAVE, 0);
}

static void test_card_after_heart(void) {
    turntable_state_t s;
    open_page(&s, TURNTABLE_PAGE_PROFILE, 0);
    click(&s, BSP_BTN_UP, 0);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, 70);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_PRESS, 180);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_DOUBLE, 5 * TURNTABLE_HEART_STEP_MS);
    turntable_state_button(&s, BSP_BTN_UP, BSP_BTN_END, 5 * TURNTABLE_HEART_STEP_MS);
    assert(s.page == TURNTABLE_PAGE_ROBOT && s.game_status == TURNTABLE_GAME_OPENING);
    assert_frame(&s, TURNTABLE_HEART, 5);

    s.game_status = TURNTABLE_GAME_UNAVAILABLE;
    click(&s, BSP_BTN_OK, 300);
    assert(s.page == TURNTABLE_PAGE_PROFILE && !turntable_state_animating(&s));
    click(&s, BSP_BTN_OK, 700);
    assert(s.page == TURNTABLE_PAGE_CONTACT);
    click(&s, BSP_BTN_DOWN, 1100);
    assert(s.page == TURNTABLE_PAGE_ROBOT && s.action == TURNTABLE_ORBIT);
    assert(s.clip == TURNTABLE_WAVE && turntable_state_animating(&s));
}

int main(void) {
    test_startup_and_wave_timing();
    const turntable_page_t pages[] = { TURNTABLE_PAGE_PROFILE, TURNTABLE_PAGE_CONTACT, TURNTABLE_PAGE_ROBOT };
    for (unsigned i = 0; i < sizeof(pages) / sizeof(pages[0]); ++i) {
        test_page_actions(pages[i]);
    }
    const struct { bsp_btn_t key; bsp_btn_ev_t event; } gestures[] = {
        {BSP_BTN_UP, BSP_BTN_CLICK}, {BSP_BTN_DOWN, BSP_BTN_CLICK},
        {BSP_BTN_OK, BSP_BTN_CLICK}, {BSP_BTN_UP, BSP_BTN_DOUBLE},
        {BSP_BTN_UP, BSP_BTN_LONG},
    };
    for (unsigned i = 0; i < sizeof(gestures) / sizeof(gestures[0]); ++i) {
        test_wake(TURNTABLE_PAGE_PROFILE, TURNTABLE_DIM_AFTER_MS, 40, gestures[i].key, gestures[i].event);
        test_wake(TURNTABLE_PAGE_PROFILE, TURNTABLE_OFF_AFTER_MS, 40, gestures[i].key, gestures[i].event);
        test_wake(TURNTABLE_PAGE_CONTACT, TURNTABLE_DIM_AFTER_MS, 15, gestures[i].key, gestures[i].event);
        test_wake(TURNTABLE_PAGE_CONTACT, TURNTABLE_OFF_AFTER_MS, 0, gestures[i].key, gestures[i].event);
    }
    test_interleaved_double();
    test_wake_end_ownership();
    for (unsigned frame = 0; frame < TURNTABLE_FRAME_COUNT; ++frame) test_heart(frame);
    test_wave_interrupts_heart();
    test_wave_interrupts_pulse();
    test_card_after_heart();
    puts("Badge card, global heart/wave/game buttons, wake, animation transitions and clock wrap: PASS");
    return 0;
}

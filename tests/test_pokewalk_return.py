"""Run the game exit worker against a simulated scheduler and persistent boot target."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PATCH = ROOT / "tools/pokewalk/badge-return.patch"

MOCKS = {
    "esp_log.h": '#define ESP_LOGE(...) ((void)0)\n',
    "world.h": '#include <stdbool.h>\nbool world_needs_starter(void);\nbool world_save_for_badge(void);\n',
    "esp_ota_ops.h": """
#include <stddef.h>
typedef struct { unsigned address; } esp_partition_t;
typedef int esp_err_t;
enum { ESP_OK, ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY };
const esp_partition_t *esp_partition_find_first(int, int, const char *);
const esp_partition_t *esp_ota_get_boot_partition(void);
int esp_ota_set_boot_partition(const esp_partition_t *);
""",
    "esp_system.h": "void esp_restart(void);\n",
    "freertos/FreeRTOS.h": "#define pdPASS 1\n",
    "freertos/task.h": """
int xTaskCreate(void (*task)(void *), const char *, unsigned, void *, unsigned, void *);
void vTaskDelete(void *);
""",
}

DRIVER = r"""
#include "badge_exit.h"
#include "esp_ota_ops.h"
#include <assert.h>
#include <setjmp.h>

static esp_partition_t badge, game;
static const esp_partition_t *next_boot = &game;
static bool missing, prevent_select, no_starter, save_ok, allow_task = true;
static unsigned saves, schedules, selections;
static void (*worker)(void *);
static jmp_buf reboot;

const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *label) {
    assert(type == ESP_PARTITION_TYPE_APP && subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY && !label);
    return missing ? NULL : &badge;
}
const esp_partition_t *esp_ota_get_boot_partition(void) { return next_boot; }
int esp_ota_set_boot_partition(const esp_partition_t *target) {
    assert(target == &badge);
    selections++;
    if (prevent_select) return -1;
    next_boot = target;
    return 0;
}
int xTaskCreate(void (*task)(void *), const char *name, unsigned size, void *arg,
                unsigned priority, void *handle) {
    schedules++;
    if (allow_task) worker = task;
    return allow_task;
}
void vTaskDelete(void *task) { assert(!task); }
bool world_needs_starter(void) { return no_starter; }
bool world_save_for_badge(void) { saves++; return save_ok; }
void esp_restart(void) { assert(next_boot == &badge); longjmp(reboot, 1); }

int main(int argc, char **argv) {
    missing = true;
    assert(!badge_select_default());
    missing = false;
    assert(badge_select_default() && badge_select_default() && selections == 1);
    allow_task = false;
    badge_exit_request();
    assert(badge_exit_failed() && !badge_exit_pending() && !worker);
    allow_task = true;
    badge_exit_request();
    badge_exit_request();
    assert(schedules == 2 && badge_exit_pending() && saves == 0);
    worker(NULL);
    assert(saves == 1 && badge_exit_failed() && !badge_exit_pending());
    next_boot = &game;
    prevent_select = true;
    save_ok = true;
    badge_exit_request();
    worker(NULL);
    assert(saves == 2 && badge_exit_failed() && next_boot == &game);
    prevent_select = false;
    no_starter = argc > 1;
    badge_exit_request();
    if (!setjmp(reboot)) { worker(NULL); assert(!"expected restart"); }
    assert(saves == (no_starter ? 2u : 3u));
    return 0;
}
"""


class ReturnToBadgeTest(unittest.TestCase):
    def test_return_worker(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            subprocess.run(["git", "apply", "--include=firmware/main/badge_exit.*", str(PATCH)],
                           cwd=root, check=True)
            main = root / "firmware/main"
            for name, text in MOCKS.items():
                path = main / name
                path.parent.mkdir(exist_ok=True)
                path.write_text(text)
            (main / "test.c").write_text(DRIVER)
            subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-I.", "test.c",
                            "badge_exit.c", "-o", "test"], cwd=main, check=True)
            for args in ([], ["fresh"]):
                subprocess.run(["./test", *args], cwd=main, check=True)


if __name__ == "__main__":
    unittest.main()

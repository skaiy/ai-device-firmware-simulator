#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/file.h>
#include <unistd.h>

#include <SDL2/SDL.h>

#include "lvgl.h"
#include "drivers/sdl/lv_sdl_keyboard.h"
#include "drivers/sdl/lv_sdl_mouse.h"
#include "drivers/sdl/lv_sdl_mousewheel.h"
#include "drivers/sdl/lv_sdl_window.h"

static const char *kPasswordLettersMap[] = {
    "a", "b", "c", "d", "e", "f", "g", "h", "i", "\n",
    "j", "k", "l", "m", "n", "o", "p", "q", "r", "\n",
    "s", "t", "u", "v", "w", "x", "y", "z", "\n",
    "UP", "123", "Del", "OK", "List", "",
};

static const char *kPasswordNumbersMap[] = {
    "1", "2", "3", "4", "\n",
    "5", "6", "7", "8", "\n",
    "9", "0", "-", "_", ".", "\n",
    "ABC", "Del", "OK", "List", "",
};

static const char *kNetworks[] = {
    "CMCC-3XkV",
    "Watcher-Lab",
    "SenseCAP-Guest",
    "Home-2.4G",
};

static lv_display_t *display;
static lv_indev_t *mousewheel_indev;
static lv_indev_t *keyboard_indev;
static lv_group_t *encoder_group;
static lv_group_t *keyboard_group;
static lv_obj_t *screen;
static lv_obj_t *status_label;
static lv_obj_t *password_textarea;
static lv_obj_t *password_matrix;
static bool numeric_mode;
static int control_socket = -1;
static int instance_lock = -1;
static bool should_exit;
static char firmware_path[PATH_MAX];
static const char *current_page = "network-list";
static char scenario_path[PATH_MAX];
static char scenario_networks[8][64];
static size_t scenario_network_count;
static char scenario_ip[64] = "192.168.1.88";

static void show_network_list(void);

static void reset_scenario(void)
{
    scenario_network_count = sizeof(kNetworks) / sizeof(kNetworks[0]);
    for (size_t index = 0; index < scenario_network_count; ++index) {
        snprintf(scenario_networks[index], sizeof(scenario_networks[index]), "%s",
                 kNetworks[index]);
    }
    snprintf(scenario_ip, sizeof(scenario_ip), "%s", "192.168.1.88");
}

static bool load_scenario_file(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        return false;
    }
    char contents[8192] = {0};
    size_t length = fread(contents, 1, sizeof(contents) - 1, file);
    fclose(file);
    contents[length] = '\0';

    reset_scenario();
    char *networks = strstr(contents, "\"networks\"");
    if (networks != NULL) {
        networks = strchr(networks, '[');
        if (networks != NULL) {
            scenario_network_count = 0;
            char *cursor = networks + 1;
            while (*cursor != '\0' && *cursor != ']' &&
                   scenario_network_count < sizeof(scenario_networks) / sizeof(scenario_networks[0])) {
                char *close = strchr(cursor, ']');
                char *start = strchr(cursor, '"');
                if (start == NULL || close == NULL || start > close) {
                    break;
                }
                char *end = strchr(start + 1, '"');
                if (end == NULL) {
                    break;
                }
                size_t network_length = (size_t)(end - start - 1);
                if (network_length >= sizeof(scenario_networks[0])) {
                    network_length = sizeof(scenario_networks[0]) - 1;
                }
                memcpy(scenario_networks[scenario_network_count], start + 1, network_length);
                scenario_networks[scenario_network_count][network_length] = '\0';
                scenario_network_count++;
                cursor = end + 1;
            }
        }
    }

    char *ip = strstr(contents, "\"connected_ip\"");
    if (ip != NULL) {
        ip = strchr(ip, ':');
        if (ip != NULL) {
            char *start = strchr(ip, '"');
            if (start != NULL) {
                char *end = strchr(start + 1, '"');
                if (end != NULL) {
                    size_t ip_length = (size_t)(end - start - 1);
                    if (ip_length >= sizeof(scenario_ip)) {
                        ip_length = sizeof(scenario_ip) - 1;
                    }
                    memcpy(scenario_ip, start + 1, ip_length);
                    scenario_ip[ip_length] = '\0';
                }
            }
        }
    }
    return scenario_network_count > 0;
}

static const char *control_socket_path(void)
{
    static char path[PATH_MAX];
    snprintf(path, sizeof(path), "/tmp/sensecap-watcher-simulator-%u.sock", (unsigned)getuid());
    return path;
}

static int acquire_instance_lock(void)
{
    static char path[PATH_MAX];
    snprintf(path, sizeof(path), "/tmp/sensecap-watcher-simulator-%u.lock",
             (unsigned)getuid());
    instance_lock = open(path, O_CREAT | O_RDWR, 0600);
    if (instance_lock < 0 || flock(instance_lock, LOCK_EX | LOCK_NB) != 0) {
        if (instance_lock >= 0) {
            close(instance_lock);
            instance_lock = -1;
        }
        return -1;
    }
    return 0;
}

static void send_control_response(int client, const char *response)
{
    (void)send(client, response, strlen(response), 0);
}

static int save_screenshot(const char *path)
{
    SDL_Renderer *renderer = (SDL_Renderer *)lv_sdl_window_get_renderer(display);
    SDL_Window *window = lv_sdl_window_get_window(display);
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(window, &width, &height);
    SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormat(
        0, width, height, 32, SDL_PIXELFORMAT_ARGB8888);
    if (renderer == NULL || surface == NULL ||
        SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888,
                             surface->pixels, surface->pitch) != 0) {
        if (surface != NULL) {
            SDL_FreeSurface(surface);
        }
        return -1;
    }
    int result = SDL_SaveBMP(surface, path);
    SDL_FreeSurface(surface);
    return result;
}

static void setup_control_socket(void)
{
    const char *path = control_socket_path();
    unlink(path);
    control_socket = socket(AF_UNIX, SOCK_STREAM, 0);
    if (control_socket < 0) {
        return;
    }

    struct sockaddr_un address = {0};
    address.sun_family = AF_UNIX;
    snprintf(address.sun_path, sizeof(address.sun_path), "%s", path);
    if (bind(control_socket, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        listen(control_socket, 4) != 0) {
        close(control_socket);
        control_socket = -1;
        unlink(path);
        return;
    }
    int flags = fcntl(control_socket, F_GETFL, 0);
    fcntl(control_socket, F_SETFL, flags | O_NONBLOCK);
}

static void handle_control_command(const char *command, int client)
{
    if (strcmp(command, "ping") == 0) {
        send_control_response(client, "{\"ok\":true,\"service\":\"simulator\"}\n");
    } else if (strcmp(command, "status") == 0) {
        char response[PATH_MAX + 256];
        snprintf(response, sizeof(response),
                 "{\"ok\":true,\"page\":\"%s\",\"scenario\":\"%s\","
                 "\"firmware\":\"%s\",\"networks\":%zu}\n",
                 current_page, scenario_path, firmware_path, scenario_network_count);
        send_control_response(client, response);
    } else if (strcmp(command, "refresh") == 0 || strcmp(command, "reload") == 0) {
        if (scenario_path[0] != '\0') {
            (void)load_scenario_file(scenario_path);
        }
        show_network_list();
        send_control_response(client, "{\"ok\":true,\"refreshed\":true}\n");
    } else if (strncmp(command, "scenario ", 9) == 0) {
        if (load_scenario_file(command + 9)) {
            snprintf(scenario_path, sizeof(scenario_path), "%s", command + 9);
            show_network_list();
            send_control_response(client, "{\"ok\":true,\"scenario_loaded\":true}\n");
        } else {
            send_control_response(client, "{\"ok\":false,\"error\":\"scenario_load_failed\"}\n");
        }
    } else if (strncmp(command, "firmware-load ", 14) == 0) {
        snprintf(firmware_path, sizeof(firmware_path), "%s", command + 14);
        send_control_response(client, "{\"ok\":true,\"firmware_loaded\":true}\n");
    } else if (strcmp(command, "firmware-clear") == 0) {
        firmware_path[0] = '\0';
        send_control_response(client, "{\"ok\":true,\"firmware_loaded\":false}\n");
    } else if (strncmp(command, "screenshot ", 11) == 0) {
        char response[256];
        int result = save_screenshot(command + 11);
        snprintf(response, sizeof(response), "{\"ok\":%s,\"path\":\"%s\"}\n",
                 result == 0 ? "true" : "false", command + 11);
        send_control_response(client, response);
    } else if (strcmp(command, "shutdown") == 0) {
        send_control_response(client, "{\"ok\":true,\"shutting_down\":true}\n");
        should_exit = true;
    } else {
        send_control_response(client, "{\"ok\":false,\"error\":\"unknown command\"}\n");
    }
}

static void process_control_socket(void)
{
    if (control_socket < 0) {
        return;
    }
    int client = accept(control_socket, NULL, NULL);
    if (client < 0) {
        return;
    }
    char command[PATH_MAX + 128] = {0};
    ssize_t length = recv(client, command, sizeof(command) - 1, 0);
    if (length > 0) {
        while (length > 0 && (command[length - 1] == '\n' || command[length - 1] == '\r')) {
            command[--length] = '\0';
        }
        handle_control_command(command, client);
    }
    close(client);
}

static void set_status(const char *text, lv_color_t color)
{
    lv_label_set_text(status_label, text);
    lv_obj_set_style_text_color(status_label, color, 0);
}

static void on_connect_clicked(lv_event_t *event)
{
    (void)event;
    lv_textarea_set_text(password_textarea, scenario_ip);
}

static void set_password_keyboard_map(void)
{
    lv_buttonmatrix_set_map(
        password_matrix, numeric_mode ? kPasswordNumbersMap : kPasswordLettersMap);
}

static void on_password_changed(lv_event_t *event)
{
    uint32_t button_id = lv_buttonmatrix_get_selected_button(password_matrix);
    const char *text = lv_buttonmatrix_get_button_text(password_matrix, button_id);
    if (text == NULL || text[0] == '\0') {
        return;
    }
    if (strcmp(text, "Del") == 0) {
        lv_textarea_delete_char(password_textarea);
    } else if (strcmp(text, "OK") == 0) {
        on_connect_clicked(event);
    } else if (strcmp(text, "List") == 0) {
        show_network_list();
    } else if (strcmp(text, "UP") == 0) {
        /* The hardware keyboard toggles case here; the simulator keeps the
         * native LVGL textarea interaction simple and uses this as a marker. */
        lv_textarea_set_placeholder_text(password_textarea, "Uppercase mode");
    } else if (strcmp(text, "123") == 0) {
        numeric_mode = true;
        set_password_keyboard_map();
    } else if (strcmp(text, "ABC") == 0) {
        numeric_mode = false;
        set_password_keyboard_map();
    } else {
        lv_textarea_add_text(password_textarea, text);
    }
}

static void on_network_clicked(lv_event_t *event)
{
    intptr_t index = (intptr_t)lv_event_get_user_data(event);
    current_page = "password";
    lv_obj_clean(screen);

    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text_fmt(title, "Password for %s", scenario_networks[index]);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 25);

    password_textarea = lv_textarea_create(screen);
    lv_obj_set_width(password_textarea, lv_pct(88));
    lv_obj_align(password_textarea, LV_ALIGN_TOP_MID, 0, 68);
    lv_textarea_set_password_mode(password_textarea, true);
    lv_textarea_set_one_line(password_textarea, true);
    lv_textarea_set_placeholder_text(password_textarea, "Enter Wi-Fi password");

    password_matrix = lv_buttonmatrix_create(screen);
    lv_obj_set_size(password_matrix, lv_pct(90), 230);
    lv_obj_align(password_matrix, LV_ALIGN_BOTTOM_MID, 0, -48);
    lv_obj_set_style_bg_opa(password_matrix, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(password_matrix, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(password_matrix, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(password_matrix, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(password_matrix, LV_RADIUS_CIRCLE, LV_PART_ITEMS);
    lv_obj_set_style_border_width(password_matrix, 0, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(password_matrix, 0, LV_PART_ITEMS);
    lv_obj_set_style_pad_all(password_matrix, 5, LV_PART_ITEMS);
    lv_obj_set_style_pad_row(password_matrix, 7, LV_PART_MAIN);
    lv_obj_set_style_pad_column(password_matrix, 7, LV_PART_MAIN);
    numeric_mode = false;
    set_password_keyboard_map();
    lv_obj_add_event_cb(password_matrix, on_password_changed, LV_EVENT_VALUE_CHANGED, NULL);

    lv_group_remove_all_objs(encoder_group);
    lv_group_add_obj(encoder_group, password_matrix);
    lv_group_focus_obj(password_matrix);

    lv_group_remove_all_objs(keyboard_group);
    lv_group_add_obj(keyboard_group, password_textarea);
    lv_group_focus_obj(password_textarea);
    lv_indev_set_group(keyboard_indev, keyboard_group);
}

static void show_network_list(void)
{
    current_page = "network-list";
    lv_obj_clean(screen);

    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "Choose Wi-Fi");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 18);

    status_label = lv_label_create(screen);
    lv_label_set_text(status_label, "Rotate mouse wheel, click to select");
    lv_obj_align(status_label, LV_ALIGN_TOP_MID, 0, 50);

    lv_obj_t *list = lv_list_create(screen);
    lv_obj_set_size(list, lv_pct(80), 282);
    lv_obj_align(list, LV_ALIGN_CENTER, 0, 28);

    lv_group_remove_all_objs(encoder_group);
    lv_obj_t *first_button = NULL;
    for (size_t i = 0; i < scenario_network_count; ++i) {
        char label[64];
        snprintf(label, sizeof(label), "%s    %s", scenario_networks[i],
                 i == 0 ? "strong" : "good");
        lv_obj_t *button = lv_list_add_button(list, NULL, label);
        if (first_button == NULL) {
            first_button = button;
        }
        lv_obj_add_event_cb(button, on_network_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_group_add_obj(encoder_group, button);
    }

    lv_group_focus_obj(first_button);
    lv_indev_set_group(mousewheel_indev, encoder_group);
    lv_indev_set_group(keyboard_indev, keyboard_group);
}

int main(void)
{
    if (acquire_instance_lock() != 0) {
        return 0;
    }
    lv_init();

    display = lv_sdl_window_create(412, 412);
    lv_sdl_window_set_title(display, "SenseCAP Watcher UI Simulator");
    lv_sdl_window_set_zoom(display, 1.35f);

    lv_sdl_mouse_create();
    mousewheel_indev = lv_sdl_mousewheel_create();
    keyboard_indev = lv_sdl_keyboard_create();
    encoder_group = lv_group_create();
    keyboard_group = lv_group_create();

    lv_obj_t *window = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(window, lv_color_black(), 0);
    lv_obj_set_style_border_width(window, 0, 0);
    lv_obj_set_style_pad_all(window, 0, 0);

    screen = lv_obj_create(window);
    lv_obj_set_size(screen, lv_pct(100), lv_pct(100));
    lv_obj_center(screen);
    lv_obj_set_style_radius(screen, 206, 0);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x10151C), 0);
    lv_obj_set_style_border_width(screen, 0, 0);
    lv_obj_set_style_pad_all(screen, 12, 0);
    lv_screen_load(window);

    setup_control_socket();
    reset_scenario();
    show_network_list();

    while (!should_exit && lv_display_get_default() != NULL) {
        process_control_socket();
        lv_timer_handler();
        SDL_Delay(5);
    }

    if (control_socket >= 0) {
        close(control_socket);
        unlink(control_socket_path());
    }
    if (instance_lock >= 0) {
        close(instance_lock);
    }
    lv_sdl_quit();
    return 0;
}

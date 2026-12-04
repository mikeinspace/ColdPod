/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "signer.h"
#include "bip39.h"
#include "memzero.h"
#include "qrcode/qrcodegen.h"

#define APP_NAME "ColdPod"
#define SEED_PATH "/seed.txt"
#define INPUT_PATH "/unsigned.psbt"
#define OUTPUT_PATH "/signed.psbt"
#define DRAFT_DIR "/unsigned"
#define RECIPIENTS_PATH "/recipients.tsv"
#define RECIPIENT_NAME_SIZE 25
#define PAPER LCD_RGBPACK(255, 247, 233)
#define INK LCD_RGBPACK(44, 32, 24)
#define SIENNA LCD_RGBPACK(103, 71, 52)
#define CLAY LCD_RGBPACK(150, 67, 6)
#define ORANGE LCD_RGBPACK(247, 147, 26)
#define APRICOT LCD_RGBPACK(255, 233, 208)
#define RULE LCD_RGBPACK(217, 185, 156)
#define EDGE 12
#define FOOTER 200
#define WORDS_PER_PAGE 8
#define QR_MAX_VERSION 5
#define DRAFT_FILE_SIZE 41
#define MAX_DRAFTS 12
#define DRAFT_ROWS 4

static struct wallet wallet;
static char mnemonic[MNEMONIC_SIZE];
static uint8_t input[PSBT_MAX];
static uint8_t output[PSBT_MAX + 110];
static char recipients[4096];
static size_t recipients_size;
static uint64_t crypto_stack[4096];
static size_t input_size;
static size_t output_size;
static bool loaded;
static int body_font;
static int heading_font;
static int amount_font;

struct draft {
    char file[DRAFT_FILE_SIZE];
    char label[RECIPIENT_NAME_SIZE];
    struct sweep review;
};

static struct draft drafts[MAX_DRAFTS];

static void derive_wallet(void)
{
    loaded = wallet_open(&wallet, mnemonic);
}

static void validate_seed(void)
{
    loaded = mnemonic_check(mnemonic);
}

static void sign_sweep(void)
{
    output_size = sweep_sign(&wallet, input, input_size, output, sizeof(output));
}

static bool run_crypto(void (*operation)(void))
{
    unsigned id = rb->create_thread(operation, crypto_stack, sizeof(crypto_stack),
                                    0, APP_NAME
                                    IF_PRIO(, PRIORITY_USER_INTERFACE)
                                    IF_COP(, CPU));
    if (id == 0) {
        return false;
    }
    rb->thread_wait(id);
    memzero(crypto_stack, sizeof(crypto_stack));
    return true;
}

/* Standard library operations used by the imported crypto code. */
size_t strlen(const char *str) { return rb->strlen(str); }
char *strchr(const char *str, int ch) { return rb->strchr(str, ch); }
int strcmp(const char *a, const char *b) { return rb->strcmp(a, b); }
int strncmp(const char *a, const char *b, size_t size)
{
    return rb->strncmp(a, b, size);
}
size_t strnlen(const char *str, size_t max_size)
{
    size_t size = 0;
    while (size < max_size && str[size]) {
        ++size;
    }
    return size;
}
void abort(void)
{
    wallet_close(&wallet);
    memzero(mnemonic, sizeof(mnemonic));
    rb->panicf(APP_NAME ": crypto failure");
    for (;;) {}
}
void secp256k1_default_illegal_callback_fn(const char *message, void *data)
{
    (void)message;
    (void)data;
    abort();
}
void secp256k1_default_error_callback_fn(const char *message, void *data)
{
    (void)message;
    (void)data;
    abort();
}

static void text_at(int x, int y, int font, unsigned color, const char *text)
{
    rb->lcd_setfont(font);
    rb->lcd_set_foreground(color);
    rb->lcd_putsxy(x, y, (const unsigned char *)text);
}

static void line(int y, const char *text)
{
    text_at(EDGE, y, body_font, INK, text);
}

static void box(int x, int y, int width, int height, unsigned color)
{
    rb->lcd_set_foreground(color);
    rb->lcd_fillrect(x, y, width, height);
}

static int text_width(int font, const char *text)
{
    int width;
    rb->lcd_setfont(font);
    rb->lcd_getstringsize((const unsigned char *)text, &width, NULL);
    return width;
}

static void screen(const char *heading)
{
    rb->lcd_set_background(PAPER);
    rb->lcd_clear_display();
    text_at(EDGE, 12, heading_font, INK, heading);
    const char *network = "Mainnet";
    int width = text_width(body_font, network);
    text_at(LCD_WIDTH - EDGE - width, 14, body_font, CLAY, network);
    box(EDGE, 41, LCD_WIDTH - 2 * EDGE, 2, ORANGE);
}

static void footer(const char *back, const char *action)
{
    box(EDGE, FOOTER, LCD_WIDTH - 2 * EDGE, 1, RULE);
    text_at(EDGE, FOOTER + 12, body_font, SIENNA, back);
    if (action) {
        int width = text_width(body_font, action) + 18;
        int x = LCD_WIDTH - EDGE - width;
        box(x, FOOTER + 9, width, 23, ORANGE);
        text_at(x + 9, FOOTER + 12, body_font, INK, action);
    }
}

static long read_button(void)
{
    long button = rb->button_get_w_tmo(HZ / 4);
    if (button != SYS_USB_CONNECTED && rb->usb_inserted()) {
        return BUTTON_MENU;
    }
    return button;
}

static long startup(void)
{
    rb->lcd_set_background(PAPER);
    rb->lcd_clear_display();
    box(0, 0, LCD_WIDTH, 5, ORANGE);
    box(LCD_WIDTH / 2 - 24, 64, 48, 4, ORANGE);
    int title_width = text_width(amount_font, APP_NAME);
    text_at((LCD_WIDTH - title_width) / 2, 86, amount_font, INK, APP_NAME);
    const char *subtitle = "Bitcoin signer for iPod Video";
    int subtitle_width = text_width(body_font, subtitle);
    text_at((LCD_WIDTH - subtitle_width) / 2, 127, body_font, SIENNA, subtitle);
    footer("MENU: Exit", "CENTER: Start");
    rb->lcd_update();
    long deadline = *rb->current_tick + 6 * HZ / 5;
    while (TIME_BEFORE(*rb->current_tick, deadline)) {
        long button = read_button();
        if (button == BUTTON_SELECT || button == BUTTON_MENU || button == SYS_USB_CONNECTED) {
            return button;
        }
        if (button != BUTTON_NONE) {
            rb->default_event_handler(button);
        }
    }
    return BUTTON_SELECT;
}

static long choose(long expected, long alternate)
{
    rb->lcd_update();
    for (;;) {
        long button = read_button();
        if (button == expected || (alternate != BUTTON_NONE && button == alternate) ||
            button == BUTTON_MENU ||
            button == SYS_USB_CONNECTED) {
            return button;
        }
        rb->default_event_handler(button);
    }
}

static void address_at(int x, int y, const char address[ADDRESS_SIZE], int columns)
{
    char part[ADDRESS_SIZE];
    for (int first = 0; address[first];) {
        int i = 0;
        while (i < columns && address[first + i]) {
            part[i] = address[first + i];
            ++i;
        }
        part[i] = '\0';
        text_at(x, y, FONT_SYSFIXED, INK, part);
        y += 15;
        first += i;
    }
}

static bool receive_qr(uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_MAX_VERSION)])
{
    char uri[sizeof("bitcoin:") + ADDRESS_SIZE];
    uint8_t scratch[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_MAX_VERSION)];
    rb->snprintf(uri, sizeof(uri), "bitcoin:%s", wallet.address);
    return qrcodegen_encodeText(uri, scratch, code, qrcodegen_Ecc_MEDIUM,
                                1, QR_MAX_VERSION, qrcodegen_Mask_AUTO, true);
}

static void draw_qr(const uint8_t *code, int left, int top, int available)
{
    const int quiet = 4;
    int side = qrcodegen_getSize(code);
    int pixels = available / (side + 2 * quiet);
    int extent = (side + 2 * quiet) * pixels;
    left += (available - extent) / 2;
    top += (available - extent) / 2;
    box(left, top, extent, extent, LCD_WHITE);
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            if (qrcodegen_getModule(code, x, y)) {
                box(left + (x + quiet) * pixels, top + (y + quiet) * pixels,
                    pixels, pixels, LCD_BLACK);
            }
        }
    }
}

static long show_receive(void)
{
    uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(QR_MAX_VERSION)];
    bool has_qr = receive_qr(code);
    for (;;) {
        screen("Receive Bitcoin");
        if (has_qr) {
            draw_qr(code, EDGE, 54, 132);
        }
        int x = has_qr ? 153 : EDGE;
        text_at(x, 77, body_font, CLAY, "Receiving Address");
        address_at(x, 105, wallet.address, 21);
        if (has_qr) {
            text_at(x, 156, body_font, SIENNA, "Play: enlarge QR");
        }
        footer("MENU: Exit", "CENTER: Review");
        long button = choose(BUTTON_SELECT, has_qr ? BUTTON_PLAY : BUTTON_NONE);
        if (button != BUTTON_PLAY) {
            return button;
        }

        rb->lcd_set_background(LCD_WHITE);
        rb->lcd_clear_display();
        int available = LCD_HEIGHT - 20;
        draw_qr(code, (LCD_WIDTH - available) / 2, 0, available);
        text_at(EDGE, LCD_HEIGHT - 17, body_font, INK, "MENU: Back");
        rb->backlight_on();
        button = choose(BUTTON_PLAY, BUTTON_SELECT);
        if (button == SYS_USB_CONNECTED || rb->usb_inserted()) {
            return button;
        }
    }
}

static long enter_phrase(unsigned word_count)
{
    size_t used = 0;
    char prefix[5] = {0};
    char heading[32];
    char typed[32];
    char letter_line[32];
    unsigned word = 0;
    unsigned length = 0;
    unsigned selection = 0;
    long button = BUTTON_NONE;

    while (word < word_count) {
        uint32_t mask = mnemonic_word_completion_mask(prefix, length);
        char choices[26];
        unsigned count = 0;
        for (unsigned i = 0; i < 26; ++i) {
            if (length < 4 && (mask & (1u << i))) {
                choices[count++] = 'a' + i;
            }
        }
        const char *candidate = length ? mnemonic_complete_word(prefix, length) : NULL;
        rb->snprintf(heading, sizeof(heading), "Seed word %u of %u", word + 1, word_count);
        rb->snprintf(typed, sizeof(typed), "Prefix: %s", prefix);
        rb->snprintf(letter_line, sizeof(letter_line), "Next letter: %c",
                     count ? choices[selection] : '-');
        screen(heading);
        line(51, typed);
        line(72, letter_line);
        if (candidate) {
            line(104, "Play confirms this word:");
            line(123, candidate);
        }
        line(163, "Wheel: choose a letter");
        line(182, "Left: erase letter or previous word");
        footer("MENU: Cancel", "CENTER: Add letter");
        rb->lcd_update();

        do {
            button = read_button();
        } while (button == BUTTON_NONE);
        if (button == BUTTON_MENU || button == SYS_USB_CONNECTED) {
            break;
        }
        switch (button & ~BUTTON_REPEAT) {
        case BUTTON_SCROLL_FWD:
            if (count) {
                selection = (selection + 1) % count;
            }
            break;
        case BUTTON_SCROLL_BACK:
            if (count) {
                selection = (selection + count - 1) % count;
            }
            break;
        case BUTTON_SELECT:
            if (count && button == BUTTON_SELECT) {
                prefix[length++] = choices[selection];
                prefix[length] = '\0';
                selection = 0;
            }
            break;
        case BUTTON_LEFT:
            if (length) {
                prefix[--length] = '\0';
                selection = 0;
            } else if (word) {
                do {
                    mnemonic[--used] = '\0';
                } while (used && mnemonic[used - 1] != ' ');
                if (used) {
                    mnemonic[--used] = '\0';
                }
                --word;
            }
            break;
        case BUTTON_PLAY:
            if (candidate && button == BUTTON_PLAY) {
                if (word) {
                    mnemonic[used++] = ' ';
                }
                size_t word_length = rb->strlen(candidate);
                rb->memcpy(mnemonic + used, candidate, word_length);
                used += word_length;
                mnemonic[used] = '\0';
                memzero(prefix, sizeof(prefix));
                length = selection = 0;
                ++word;
            }
            break;
        default:
            rb->default_event_handler(button);
            break;
        }
    }

    memzero(prefix, sizeof(prefix));
    memzero(typed, sizeof(typed));
    memzero(letter_line, sizeof(letter_line));
    return button;
}

static size_t read_file(const char *path, void *buffer, size_t capacity)
{
    int fd = rb->open(path, O_RDONLY);
    if (fd < 0) {
        return 0;
    }
    off_t size = rb->ffilesize(fd);
    bool ok = size > 0 && size <= (off_t)capacity &&
              rb->read(fd, buffer, size) == size;
    rb->close(fd);
    return ok ? size : 0;
}

static bool read_seed(void)
{
    size_t size = read_file(SEED_PATH, mnemonic, sizeof(mnemonic) - 1);
    return mnemonic_normalize(mnemonic, size);
}

static bool recipient_name(const char *address, char name[RECIPIENT_NAME_SIZE])
{
    size_t size = recipients_size;
    bool found = false;
    for (size_t start = 0; start < size;) {
        size_t end = start;
        while (end < size && recipients[end] != '\n') {
            ++end;
        }
        size_t next = end + 1;
        if (end > start && recipients[end - 1] == '\r') {
            --end;
        }
        if (end > start + ADDRESS_SIZE && recipients[end - ADDRESS_SIZE] == '\t' &&
            rb->memcmp(recipients + end - ADDRESS_SIZE + 1, address, ADDRESS_SIZE - 1) == 0) {
            size_t length = end - ADDRESS_SIZE - start;
            if (found || length >= RECIPIENT_NAME_SIZE) {
                return false;
            }
            for (size_t i = 0; i < length; ++i) {
                if (recipients[start + i] < ' ' || recipients[start + i] > '~') {
                    return false;
                }
            }
            rb->memcpy(name, recipients + start, length);
            name[length] = '\0';
            found = true;
        }
        start = next;
    }
    return found;
}

static unsigned list_drafts(void)
{
    DIR *directory = rb->opendir(DRAFT_DIR);
    if (!directory) {
        return 0;
    }
    unsigned count = 0;
    struct dirent *entry;
    while (count < MAX_DRAFTS && !rb->usb_inserted() && (entry = rb->readdir(directory))) {
        size_t length = rb->strlen(entry->d_name);
        if (length <= 5 || length >= DRAFT_FILE_SIZE || entry->d_name[0] == '.' ||
            rb->strcmp(entry->d_name + length - 5, ".psbt") != 0) {
            continue;
        }
        char path[sizeof(DRAFT_DIR "/") + DRAFT_FILE_SIZE];
        rb->snprintf(path, sizeof(path), DRAFT_DIR "/%s", entry->d_name);
        size_t size = read_file(path, input, sizeof(input));
        struct draft item;
        if (!size || !sweep_review(&wallet, input, size, &item.review)) {
            continue;
        }
        rb->memcpy(item.file, entry->d_name, length + 1);
        if (!recipient_name(item.review.recipient, item.label)) {
            size_t label_length = length - 5;
            if (label_length >= sizeof(item.label)) {
                label_length = sizeof(item.label) - 1;
            }
            rb->memcpy(item.label, item.file, label_length);
            item.label[label_length] = '\0';
        }
        unsigned index = count;
        while (index && rb->strcmp(drafts[index - 1].file, item.file) > 0) {
            drafts[index] = drafts[index - 1];
            --index;
        }
        drafts[index] = item;
        ++count;
    }
    rb->closedir(directory);
    return count;
}

static long pick_draft(unsigned count, unsigned *selected)
{
    *selected = 0;
    for (;;) {
        screen("Choose recipient");
        unsigned first = (*selected / DRAFT_ROWS) * DRAFT_ROWS;
        for (unsigned index = first; index < count && index < first + DRAFT_ROWS; ++index) {
            int y = 53 + 34 * (index - first);
            if (index == *selected) {
                box(EDGE, y, LCD_WIDTH - 2 * EDGE, 31, APRICOT);
                box(EDGE, y, 3, 31, ORANGE);
            }
            char amount[28];
            rb->snprintf(amount, sizeof(amount), "%llu sat",
                         (unsigned long long)drafts[index].review.amount);
            int width = text_width(FONT_SYSFIXED, amount);
            int label_font = text_width(body_font, drafts[index].label) + width >
                             LCD_WIDTH - 2 * EDGE - 27 ? FONT_SYSFIXED : body_font;
            text_at(EDGE + 8, y + (label_font == FONT_SYSFIXED ? 10 : 6),
                    label_font, INK, drafts[index].label);
            text_at(LCD_WIDTH - EDGE - 8 - width, y + 10, FONT_SYSFIXED, SIENNA, amount);
        }
        footer("MENU: Exit", "CENTER: Review");
        rb->lcd_update();
        long button;
        do {
            button = read_button();
        } while (button == BUTTON_NONE);
        if (button == BUTTON_SELECT || button == BUTTON_MENU || button == SYS_USB_CONNECTED) {
            return button;
        }
        switch (button & ~BUTTON_REPEAT) {
        case BUTTON_SCROLL_FWD:
        case BUTTON_RIGHT:
            if (*selected + 1 < count) {
                ++*selected;
            }
            break;
        case BUTTON_SCROLL_BACK:
        case BUTTON_LEFT:
            if (*selected) {
                --*selected;
            }
            break;
        default:
            rb->default_event_handler(button);
            break;
        }
    }
}

static long choose_transaction(char *input_path, size_t in_size, char *output_path, size_t out_size)
{
    unsigned count = list_drafts();
    if (rb->usb_inserted()) {
        return BUTTON_MENU;
    }
    if (count == 0) {
        rb->snprintf(input_path, in_size, "%s", INPUT_PATH);
        rb->snprintf(output_path, out_size, "%s", OUTPUT_PATH);
        return BUTTON_SELECT;
    }
    unsigned selected;
    long button = pick_draft(count, &selected);
    if (button == BUTTON_SELECT) {
        const char *file = drafts[selected].file;
        rb->snprintf(input_path, in_size, DRAFT_DIR "/%s", file);
        rb->snprintf(output_path, out_size, "/signed-%s", file);
    }
    return button;
}

static long preview_seed(void)
{
    unsigned words = 1;
    for (const char *letter = mnemonic; *letter; ++letter) {
        words += *letter == ' ';
    }
    unsigned page = 0;
    unsigned pages = (words + WORDS_PER_PAGE - 1) / WORDS_PER_PAGE;
    long button;
    for (;;) {
        screen("Seed words");
        char label[40];
        rb->snprintf(label, sizeof(label), "Page %u of %u", page + 1, pages);
        text_at(EDGE, 55, body_font, CLAY, label);
        const char *begin = mnemonic;
        const unsigned first = page * WORDS_PER_PAGE;
        for (unsigned i = 0; i < words && i < first + WORDS_PER_PAGE; ++i) {
            const char *end = begin;
            while (*end && *end != ' ') {
                ++end;
            }
            if (i >= first) {
                unsigned cell = i - first;
                rb->snprintf(label, sizeof(label), "%2u  %.*s", i + 1,
                             (int)(end - begin), begin);
                text_at(EDGE + 148 * (cell % 2), 83 + 23 * (cell / 2),
                        body_font, INK, label);
            }
            begin = *end ? end + 1 : end;
        }
        memzero(label, sizeof(label));
        footer("MENU: Hide words", pages > 1 ? "WHEEL: Page" : NULL);
        rb->lcd_update();
        do {
            button = read_button();
        } while (button == BUTTON_NONE);
        if (button == BUTTON_MENU || button == SYS_USB_CONNECTED) {
            break;
        }
        switch (button & ~BUTTON_REPEAT) {
        case BUTTON_SCROLL_FWD:
        case BUTTON_RIGHT:
            if (page + 1 < pages) {
                ++page;
            }
            break;
        case BUTTON_SCROLL_BACK:
        case BUTTON_LEFT:
            if (page) {
                --page;
            }
            break;
        default:
            rb->default_event_handler(button);
            break;
        }
    }
    memzero(mnemonic, sizeof(mnemonic));
    screen("Load a seed");
    rb->lcd_update();
    return button;
}

static long import_seed(void)
{
    for (;;) {
        screen("Load a seed");
        box(EDGE, 55, LCD_WIDTH - 2 * EDGE, 51, APRICOT);
        box(EDGE, 55, 3, 51, ORANGE);
        text_at(EDGE + 10, 62, body_font, CLAY, "Use Seed file");
        text_at(EDGE + 10, 80, heading_font, INK, "seed.txt");
        line(123, "The plaintext file stays on the iPod.");
        line(155, "Play: show seed words");
        footer("MENU: Exit", "CENTER: Load");
        long button = choose(BUTTON_SELECT, BUTTON_PLAY);
        if (button != BUTTON_SELECT && button != BUTTON_PLAY) {
            return button;
        }
        if (!read_seed()) {
            memzero(mnemonic, sizeof(mnemonic));
            rb->splash(HZ * 3, "Missing or invalid seed.txt.");
            continue;
        }
        if (button == BUTTON_SELECT) {
            return button;
        }
        loaded = false;
        if (!run_crypto(validate_seed) || !loaded || rb->usb_inserted()) {
            memzero(mnemonic, sizeof(mnemonic));
            rb->splash(HZ * 3, "Invalid BIP39 seed file.");
            continue;
        }
        button = preview_seed();
        if (button == SYS_USB_CONNECTED || rb->usb_inserted()) {
            return button;
        }
    }
}

static long approve_sweep(void)
{
    bool holding = false;
    long started = 0;
    int last_progress = 0;
    rb->lcd_update();
    for (;;) {
        long button = read_button();
        if (button == BUTTON_MENU || button == SYS_USB_CONNECTED) {
            return button;
        }
        long now = *rb->current_tick;
        if (button == BUTTON_PLAY) {
            started = now;
            holding = true;
        }
        if (!(rb->button_status() & BUTTON_PLAY) || button == (BUTTON_PLAY | BUTTON_REL)) {
            holding = false;
        }
        if (holding && !TIME_BEFORE(now, started + HZ)) {
            return BUTTON_PLAY;
        }
        int progress = holding ? (LCD_WIDTH - 2 * EDGE) * (now - started) / HZ : 0;
        if (progress != last_progress) {
            box(EDGE, FOOTER - 6, LCD_WIDTH - 2 * EDGE, 3, RULE);
            if (progress) {
                box(EDGE, FOOTER - 6, progress, 3, ORANGE);
            }
            rb->lcd_update_rect(EDGE, FOOTER - 6, LCD_WIDTH - 2 * EDGE, 3);
            last_progress = progress;
        }
        if (button != BUTTON_NONE) {
            rb->default_event_handler(button);
        }
    }
}

static bool write_psbt(const char *path, size_t size)
{
    int fd = rb->open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) {
        return false;
    }
    bool complete = rb->write(fd, output, size) == (ssize_t)size;
    if (rb->close(fd) != 0 || !complete) {
        rb->remove(path);
        return false;
    }
    return true;
}

enum plugin_status plugin_start(const void *parameter)
{
    (void)parameter;
    enum plugin_status status = PLUGIN_OK;
    struct sweep review;
    char amount_line[48];
    char fee_line[48];
    char name[RECIPIENT_NAME_SIZE];
    char input_path[sizeof(DRAFT_DIR "/") + DRAFT_FILE_SIZE];
    char output_path[sizeof("/signed-") + DRAFT_FILE_SIZE];

    if (rb->usb_inserted()) {
        rb->splash(HZ * 3, "Disconnect USB before opening the signer.");
        return PLUGIN_OK;
    }

    unsigned old_foreground = rb->lcd_get_foreground();
    unsigned old_background = rb->lcd_get_background();
    int old_mode = rb->lcd_get_drawmode();
    fb_data *old_backdrop = rb->lcd_get_backdrop();
    rb->audio_stop();
    rb->lcd_set_backdrop(NULL);
    rb->lcd_set_drawmode(DRMODE_SOLID);
    int body = rb->font_load(FONT_DIR "/15-Adobe-Helvetica.fnt");
    int heading = rb->font_load(FONT_DIR "/18-Adobe-Helvetica-Bold.fnt");
    int large = rb->font_load(FONT_DIR "/27-Adobe-Helvetica-Bold.fnt");
    body_font = body >= 0 ? body : FONT_SYSFIXED;
    heading_font = heading >= 0 ? heading : body_font;
    amount_font = large >= 0 ? large : heading_font;

    long button = startup();
    if (button != BUTTON_SELECT) {
        goto done;
    }
    screen(APP_NAME);
    line(56, "Choose how to load a BIP39 seed.");
    line(82, "Play: use seed.txt");
    line(126, "Center: enter 12 words");
    line(149, "Left: 18 words     Right: 24 words");
    footer("MENU: Exit", NULL);
    rb->lcd_update();
    unsigned words = 0;
    while (!words) {
        button = read_button();
        switch (button) {
        case BUTTON_SELECT: words = 12; break;
        case BUTTON_LEFT: words = 18; break;
        case BUTTON_RIGHT: words = 24; break;
        case BUTTON_PLAY: goto load_file;
        case BUTTON_MENU:
        case SYS_USB_CONNECTED: goto done;
        default: rb->default_event_handler(button); break;
        }
    }
    button = enter_phrase(words);
    if (button != BUTTON_PLAY || rb->usb_inserted()) {
        goto done;
    }
    goto derive;

load_file:
    button = import_seed();
    if (button != BUTTON_SELECT) {
        goto done;
    }

derive:
    if (rb->usb_inserted()) {
        goto done;
    }
    screen("Deriving address");
    rb->lcd_update();
    loaded = false;
    bool derived = run_crypto(derive_wallet);
    memzero(mnemonic, sizeof(mnemonic));
    if (rb->usb_inserted()) {
        goto done;
    }
    if (!derived || !loaded) {
        rb->splash(HZ * 3, "Invalid BIP39 phrase.");
        goto done;
    }

    button = show_receive();
    if (button != BUTTON_SELECT) {
        goto done;
    }

    recipients_size = read_file(RECIPIENTS_PATH, recipients, sizeof(recipients));
    button = choose_transaction(input_path, sizeof(input_path), output_path, sizeof(output_path));
    if (button != BUTTON_SELECT) {
        goto done;
    }
    input_size = read_file(input_path, input, sizeof(input));
    if (!input_size || !sweep_review(&wallet, input, input_size, &review)) {
        rb->splash(HZ * 4, "Missing or unsupported PSBT. See README.");
        goto done;
    }
    if (rb->file_exists(output_path)) {
        screen("Signed file already exists");
        line(60, "Move the previous signed file to retry.");
        text_at(EDGE, 108, FONT_SYSFIXED, CLAY, output_path + 1);
        footer("MENU: Exit", "CENTER: Done");
        button = choose(BUTTON_SELECT, BUTTON_NONE);
        goto done;
    }
    rb->snprintf(amount_line, sizeof(amount_line), "%llu sat",
                 (unsigned long long)review.amount);
    rb->snprintf(fee_line, sizeof(fee_line), "Fee  %llu sat",
                 (unsigned long long)review.fee);

    screen("Review transaction");
    box(EDGE, 54, LCD_WIDTH - 2 * EDGE, 55, APRICOT);
    text_at(EDGE + 8, 58, body_font, CLAY, "Amount");
    text_at(EDGE + 8, 75, amount_font, INK, amount_line);
    line(119, fee_line);
    if (recipient_name(review.recipient, name)) {
        text_at(EDGE, 147, body_font, CLAY, name);
    } else {
        text_at(EDGE, 147, body_font, CLAY, "Recipient");
    }
    address_at(EDGE, 172, review.recipient, ADDRESS_SIZE - 1);
    footer("MENU: Cancel", "HOLD PLAY: Sign");
    button = approve_sweep();
    if (button != BUTTON_PLAY) {
        goto done;
    }

    screen("Signing sweep...");
    rb->lcd_update();
    output_size = 0;
    bool signed_ok = run_crypto(sign_sweep);
    wallet_close(&wallet);
    if (rb->usb_inserted()) {
        goto done;
    }
    if (!signed_ok || !output_size) {
        rb->splash(HZ * 3, "Signing failed.");
    } else if (!write_psbt(output_path, output_size)) {
        rb->splash(HZ * 4, "Cannot save signed file.");
    } else {
        screen("Transaction signed");
        if (rb->strcmp(output_path, OUTPUT_PATH) == 0) {
            text_at(EDGE, 67, heading_font, CLAY, "Saved signed.psbt");
        } else {
            text_at(EDGE, 67, heading_font, CLAY, "Saved signed file");
            text_at(EDGE, 105, FONT_SYSFIXED, INK, output_path + 1);
        }
        line(138, "Ready to copy to your computer.");
        footer("MENU: Exit", "CENTER: Done");
        button = choose(BUTTON_SELECT, BUTTON_NONE);
    }
done:
    wallet_close(&wallet);
    memzero(mnemonic, sizeof(mnemonic));
    rb->lcd_clear_display();
    rb->lcd_update();
    rb->lcd_set_backdrop(old_backdrop);
    rb->lcd_set_foreground(old_foreground);
    rb->lcd_set_background(old_background);
    rb->lcd_set_drawmode(old_mode);
    rb->lcd_setfont(FONT_UI);
    if (large >= 0) {
        rb->font_unload(large);
    }
    if (heading >= 0) {
        rb->font_unload(heading);
    }
    if (body >= 0) {
        rb->font_unload(body);
    }
    if (button == SYS_USB_CONNECTED) {
        rb->default_event_handler(button);
        status = PLUGIN_USB_CONNECTED;
    }
    return status;
}

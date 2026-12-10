/*
 * utfc - UTF Compression Test & Hex-Dump Runner
 *
 * Copyright (C) 2026 Hans Carlos Hofmann / carlos@hchs.de
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>
#include <signal.h>
#include "utfc.h"

#define COL_RESET      "\033[0m"
#define COL_MODE       "\033[1;35m"
#define COL_EXT_PRE    "\033[1;33m"
#define COL_PRE_POST   "\033[0;37m"
#define COL_PAGE_SHIFT "\033[0;31m"
#define COL_CHAR_DATA  "\033[0;32m"
#define COL_RAW_FALLB  "\033[0;37m"
#define COL_ERR_BG     "\033[1;41m"
#define COL_OK         "\033[1;32m"

static volatile sig_atomic_t keep_running = 1;
void handle_sigint(int sig) { (void)sig; keep_running = 0; }

void print_colored_compressed(FILE *out_fp, const uint8_t *comp, int c_len) {
    if (c_len <= 0) return;

    int pos = 0;
    uint8_t raw_mode = comp[pos++];
    int mode = raw_mode & 0x7F;
    fprintf(out_fp, COL_MODE "%02X" COL_RESET, raw_mode);

    if (mode == 0) {
        while (pos < c_len) {
            fprintf(out_fp, COL_RAW_FALLB "%02X" COL_RESET, comp[pos++]);
        }
        fprintf(out_fp, "\n");
        return;
    }

    int m = mode - 1;
    int typ = m % 3;
    m /= 3;
    int pre = m % 10;
    int post = m / 10;

    if (pre == 9 && pos < c_len) {
        uint8_t ext = comp[pos++];
        pre += (int)ext;
        fprintf(out_fp, COL_EXT_PRE "%02X" COL_RESET, ext);
    }

    const char *typ_str = (typ == 0) ? "UTF8" : (typ == 1) ? "UTF16BE" : "UTF16LE";

    for (int i = 0; i < pre && pos < c_len; i++) {
        fprintf(out_fp, COL_PRE_POST "%02X" COL_RESET, comp[pos++]);
    }

    int payload_end = c_len - post;
    if (payload_end < pos) payload_end = pos;

    while (pos < payload_end) {
        uint8_t b = comp[pos++];
        if (b & 0x80) {
            fprintf(out_fp, COL_PAGE_SHIFT "%02X" COL_RESET, b);
        } else {
            fprintf(out_fp, COL_CHAR_DATA "%02X" COL_RESET, b);
        }
    }

    while (pos < c_len) {
        fprintf(out_fp, COL_PRE_POST "%02X" COL_RESET, comp[pos++]);
    }

    fprintf(out_fp, " [%s pre:%d post:%d]\n", typ_str, pre, post);
}

int parse_hex_line(const char *line, uint8_t *buf, int max_bytes) {
    int count = 0;
    const char *p = line;
    while (*p != '\0') {
        while (*p && (isspace((unsigned char)*p) || *p == ':' || *p == ',' || *p == '-')) p++;
        if (*p == '\0' || *p == '#' || (*p == '/' && *(p + 1) == '/')) break;
        if (isxdigit((unsigned char)p[0]) && isxdigit((unsigned char)p[1])) {
            if (count >= max_bytes) break;
            char hex_pair[3] = { p[0], p[1], '\0' };
            buf[count++] = (uint8_t)strtol(hex_pair, NULL, 16);
            p += 2;
        } else break;
    }
    return count;
}

int main(int argc, char *argv[]) {
    signal(SIGINT, handle_sigint);
    FILE *in_fp = stdin, *out_fp = stdout;
    if (argc >= 2 && strcmp(argv[1], "-") != 0) {
        in_fp = fopen(argv[1], "r");
        if (!in_fp) { perror("Eingabedatei"); return 1; }
    }
    if (argc >= 3 && strcmp(argv[2], "-") != 0) {
        out_fp = fopen(argv[2], "w");
        if (!out_fp) { perror("Ausgabedatei"); if (in_fp != stdin) fclose(in_fp); return 1; }
    }

    fprintf(out_fp, "UtfC: "
            COL_MODE "Mode " COL_RESET
            COL_EXT_PRE "ExtPre " COL_RESET
            COL_PAGE_SHIFT "Page(8x) " COL_RESET
            COL_CHAR_DATA "Char(0..7F) " COL_RESET
            COL_PRE_POST "Pre/Post/Raw " COL_RESET
            COL_ERR_BG "Err" COL_RESET "\n");

    char line_buf[16384];
    uint8_t orig_pkt[4096], comp_pkt[4500], decomp_pkt[4500];
    long paket_nr = 0, fehler_pakete = 0;
    long long gesamt_orig_bytes = 0, gesamt_comp_bytes = 0;

    while (keep_running && fgets(line_buf, sizeof(line_buf), in_fp) != NULL) {
        int orig_len = parse_hex_line(line_buf, orig_pkt, sizeof(orig_pkt));
        if (orig_len <= 0) continue;
        paket_nr++;

        fprintf(out_fp, "#%ld  IN(%d):", paket_nr, orig_len);
        for (int i = 0; i < orig_len; i++) fprintf(out_fp, "%02X", orig_pkt[i]);
        fprintf(out_fp, "\n");

        int comp_len = UtfC_Compress(orig_pkt, orig_len, comp_pkt, sizeof(comp_pkt));
        if (comp_len < 0) {
            fprintf(out_fp, COL_ERR_BG "UTFC_ERR:%d" COL_RESET "\n", comp_len);
            fehler_pakete++;
            continue;
        }

        gesamt_orig_bytes += orig_len;
        gesamt_comp_bytes += comp_len;

        fprintf(out_fp, "#%ld CMP(%d,%+d):", paket_nr, comp_len, comp_len - orig_len);
        print_colored_compressed(out_fp, comp_pkt, comp_len);

        memset(decomp_pkt, 0, sizeof(decomp_pkt));
        int decomp_len = UtfC_Decompress(comp_pkt, comp_len, decomp_pkt, sizeof(decomp_pkt));

        fprintf(out_fp, "#%ld OUT(%d):", paket_nr, decomp_len);
        bool hat_fehler = (decomp_len != orig_len);
        int max_cmp = (decomp_len > orig_len) ? decomp_len : orig_len;
        for (int i = 0; i < max_cmp; i++) {
            if (i < decomp_len && i < orig_len && decomp_pkt[i] == orig_pkt[i]) {
                fprintf(out_fp, "%02X", decomp_pkt[i]);
            } else if (i < decomp_len) {
                fprintf(out_fp, COL_ERR_BG "%02X" COL_RESET, decomp_pkt[i]);
                hat_fehler = true;
            } else {
                fprintf(out_fp, COL_ERR_BG "__" COL_RESET);
                hat_fehler = true;
            }
        }

        if (hat_fehler) {
            fprintf(out_fp, COL_ERR_BG "[ERR:%d]" COL_RESET "\n", decomp_len);
            fehler_pakete++;
        } else {
            fprintf(out_fp, COL_OK "[OK]" COL_RESET "\n");
        }
    }

    if (in_fp != stdin) fclose(in_fp);

    fprintf(out_fp, "--- Pkts:%ld Err:%ld", paket_nr, fehler_pakete);
    if (paket_nr > 0 && gesamt_orig_bytes > 0) {
        long long delta = gesamt_orig_bytes - gesamt_comp_bytes;
        double avg = (double)delta / (double)paket_nr;
        double pct = ((double)delta / (double)gesamt_orig_bytes) * 100.0;
        fprintf(out_fp, " Orig:%lldB Cmp:%lldB %s:%lldB(%.1f%%) Avg:%.2fB/Pkt",
                gesamt_orig_bytes, gesamt_comp_bytes, (delta >= 0) ? "Saved" : "Added",
                (delta >= 0) ? delta : -delta, (delta >= 0) ? pct : -pct, (delta >= 0) ? avg : -avg);
    }
    fprintf(out_fp, " ---\n");

    if (out_fp != stdout) fclose(out_fp);
    return (fehler_pakete > 0) ? 1 : 0;
}

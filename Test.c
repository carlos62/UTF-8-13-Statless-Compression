#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "utfc.h"

#define BUF_SIZE 4096

static void run_roundtrip(const char *name, const uint8_t *data, int len, int expect_compressed) {
    uint8_t comp[BUF_SIZE];
    uint8_t decomp[BUF_SIZE];

    memset(comp, 0xAA, sizeof(comp));
    memset(decomp, 0x55, sizeof(decomp));

    int comp_len = UtfC_Compress(data, len, comp, sizeof(comp));
    assert(comp_len > 0);

    int decomp_len = UtfC_Decompress(comp, comp_len, decomp, sizeof(decomp));
    assert(decomp_len == len);
    assert(memcmp(data, decomp, (size_t)len) == 0);

    int is_compressed = ((comp[0] & 0x7F) != 0);
    assert(is_compressed == expect_compressed);

    printf("[OK] %-38s | Orig: %4d B -> Comp: %4d B (%5.1f%%) | Mode: %s\n",
           name, len, comp_len, (100.0 * comp_len) / len,
           is_compressed ? "COMPRESSED" : "FALLBACK");
}

int main(void) {
    /* 1. Kurzes Paket <= 20 Bytes (muss auf Fallback gehen) */
    const char *short_msg = "Hallo Welt!";
    run_roundtrip("1. Kurzes Paket (<= 20 B)", (const uint8_t *)short_msg, (int)strlen(short_msg), 0);

    /* 2. Langes reines ASCII (Fallback erwartet, da 1 Byte -> 1 Byte + Header) */
    const char *ascii = "GET /api/v1/status HTTP/1.1\r\nHost: example.com\r\nUser-Agent: TestClient\r\n\r\n";
    run_roundtrip("2. Langes reines ASCII", (const uint8_t *)ascii, (int)strlen(ascii), 0);

    /* 3. Kyrillischer Text (Primaerseite 8 -> schaltet Zustand dauerhaft um) */
    const char *ru = "Привет мир! Это тестовое сообщение для проверки сжатия текста.";
    run_roundtrip("3. UTF-8 Kyrillisch (Primaerseite)", (const uint8_t *)ru, (int)strlen(ru), 1);

    /* 4. Deutscher Text mit wenigen Umlauten (Sekundaerseite 1 -> kein Gewinn -> Fallback) */
    const char *de_few = "Übermäßige Ölförderung führt zu Ärger in Würzburg und Köln – täglich!";
    run_roundtrip("4. Deutsch wenig Umlaute (Fallback)", (const uint8_t *)de_few, (int)strlen(de_few), 0);

    /* 5. Emojis / 4-Byte UTF-8 (Astral Planes, 3-Byte-Zustandswechsel) */
    const char *emoji = "🚀🔥🎉👍😀😁😂🤣😃😄😅😆😉😊😋😎😍😘🥰😗😙😚";
    run_roundtrip("5. Emojis 4-Byte UTF-8", (const uint8_t *)emoji, (int)strlen(emoji), 1);

    /* 6. UTF-16BE Text inkl. Surrogate-Paar (U+1F680 = D83D DE80) */
    uint8_t utf16be[64];
    int p16 = 0;
    const char *hello = "Hallo Welt! ";
    for (size_t i = 0; i < strlen(hello); i++) {
        utf16be[p16++] = 0x00;
        utf16be[p16++] = (uint8_t)hello[i];
    }
    for (int i = 0; i < 4; i++) {
        utf16be[p16++] = 0xD8; utf16be[p16++] = 0x3D;
        utf16be[p16++] = 0xDE; utf16be[p16++] = 0x80;
    }
    run_roundtrip("6. UTF-16BE mit Surrogates", utf16be, p16, 1);

    /* 7. UTF-16LE Text */
    uint8_t utf16le[64];
    for (int i = 0; i < p16; i += 2) {
        utf16le[i] = utf16be[i + 1];
        utf16le[i + 1] = utf16be[i];
    }
    run_roundtrip("7. UTF-16LE mit Surrogates", utf16le, p16, 1);

    /* 8. Binaer-Header (pre = 25 Bytes > 9 -> 2-Byte Header) + Kyrillisch + Binaer-Trailer (post = 2 Bytes) */
    uint8_t mixed[256];
    int mlen = 0;
    for (int i = 0; i < 25; i++) {
        mixed[mlen++] = (uint8_t)(0x80 + i);
    }
    memcpy(mixed + mlen, ru, strlen(ru));
    mlen += (int)strlen(ru);
    mixed[mlen++] = 0xFF;
    mixed[mlen++] = 0xFE;
    run_roundtrip("8. Binaer-Header (25B) + UTF-8 + Trailer", mixed, mlen, 1);

    /* 9. Zufalls-Binaerdaten (muss sauber auf Fallback gehen) */
    uint8_t rand_bin[128];
    for (int i = 0; i < 128; i++) {
        rand_bin[i] = (uint8_t)((i * 73 + 19) & 0xFF);
    }
    run_roundtrip("9. Binaerdaten (Fallback-Test)", rand_bin, sizeof(rand_bin), 0);

    /* 10. Negativ-Tests fuer beschaedigte Netzwerkpakete in UtfD */
    uint8_t out[BUF_SIZE];
    uint8_t bad_pkt1[] = { 91, 0x01, 0x02 }; /* post=3, pre=0, aber nur 2 Bytes Nutzdaten */
    assert(UtfC_Decompress(bad_pkt1, sizeof(bad_pkt1), out, sizeof(out)) < 0);

    uint8_t bad_pkt2[] = { 28 }; /* pre=9 erwartet Folgebyte, fehlt aber */
    assert(UtfC_Decompress(bad_pkt2, sizeof(bad_pkt2), out, sizeof(out)) < 0);

    uint8_t bad_pkt3[] = { 1, 0x80, 0x81 }; /* Abgeschnittene Multi-Byte-Sequenz im Payload */
    assert(UtfC_Decompress(bad_pkt3, sizeof(bad_pkt3), out, sizeof(out)) < 0);

    printf("\nAlle 10 Tests erfolgreich bestanden!\n");
    return 0;
}

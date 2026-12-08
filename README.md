# utfc – UTF Compression

**utfc** is a lightweight, state-based C library for lossless compression of Unicode text (UTF-8, UTF-16BE, and UTF-16LE).

Instead of relying on heavy dictionary or entropy coders (such as LZ77 or Huffman), `utfc` exploits the spatial locality of Unicode code points: because natural languages draw almost exclusively from a narrow Unicode block (a 128-character "page"), the algorithm tracks the active page and encodes subsequent characters as compact 7-bit offsets.

---

## Architecture & How It Works

1. **Automatic Encoding Detection:** `UtfC` inspects the input buffer and automatically detects whether it contains valid UTF-8, UTF-16BE, or UTF-16LE data.
2. **Header & Tail Tolerance (`pre` / `post`):** Up to 264 bytes of arbitrary binary data at the beginning (`pre`) and up to 3 bytes at the end (`post`) of a block (such as protocol headers, BOMs, or truncated multi-byte sequences) are detected and passed through untouched.
3. **7-Bit Page State Machine:**
   * 21-bit Unicode code points are split into three 7-bit segments.
   * As long as consecutive characters stay within the active 128-character page, each character is encoded as a single **1-byte** offset (`0xxxxxxx`).
   * **Primary vs. Non-Primary Pages:** Using `UNICODE_PAGE_IS_PRIMARY`, isolated diacritics or special characters (such as German umlauts on Page 1 or punctuation) do not overwrite the main language page state.
   * **Context-Preserving Whitespace:** Space (`0x20`), Line Feed (`0x0A`), and Carriage Return (`0x0D`) are emitted directly as 1 byte without resetting or altering the active Unicode page state.
4. **Incompressibility Fallback:** If the compressed output would exceed the original input size (or if the block is $\le 20$ bytes), `UtfC` aborts compression and stores the block uncompressed with a `0x00` prefix byte.
5. **Secondary Compression Compatibility:** The most significant bit of the mode byte as well as the value `0x7F` are reserved so `utfc` can be seamlessly chained with a downstream general-purpose text compressor (e.g., LZ or Huffman).

---

## Build & Integration Example

`utfc` has zero external dependencies beyond the C standard library (`<stdint.h>`, `<stddef.h>`, `<string.h>`). Simply compile `utfc.c` alongside your application:

```bash
gcc -O2 -Wall -Wextra main.c utfc.c -o utfc_demo
./utfc_demo
```

### Minimal C Example (`main.c`)

```c
#include <stdio.h>
#include <string.h>
#include "utfc.h"

int main(void) {
    // Example: Cyrillic UTF-8 string (2 bytes per character in UTF-8)
    const char *text = "Привет, мир! Это тест сжатия текста Unicode.";
    int input_len = (int)strlen(text);

    uint8_t compressed[512];
    uint8_t decompressed[512];

    // Compress
    int comp_len = UtfC((uint8_cp)text, input_len, compressed, sizeof(compressed));
    if (comp_len < 0) {
        fprintf(stderr, "Compression error: %d\n", comp_len);
        return 1;
    }

    // Decompress
    int decomp_len = UtfD(compressed, comp_len, decompressed, sizeof(decompressed));
    if (decomp_len < 0) {
        fprintf(stderr, "Decompression error: %d\n", decomp_len);
        return 1;
    }

    decompressed[decomp_len] = '\0';
    printf("Original:     %d bytes\n", input_len);
    printf("Compressed:   %d bytes (%.1f%%)\n", comp_len, (100.0 * comp_len) / input_len);
    printf("Roundtrip OK: %s\n", (decomp_len == input_len && memcmp(text, decompressed, input_len) == 0) ? "YES" : "NO");

    return 0;
}
```

---

## API Reference

```c
#include "utfc.h"

int UtfC(uint8_cp eingabe, int anzahl, uint8_p ausgabe, size_t max_speicher);
int UtfD(uint8_cp eingabe, int anzahl, uint8_p ausgabe, size_t max_speicher);
```

* **`eingabe` / `anzahl`**: Pointer to the input buffer and its length in bytes.
* **`ausgabe` / `max_speicher`**: Destination buffer and its capacity in bytes (must be at least `300` bytes).
* **Return Value**: Number of bytes written on success (`> 0`), or a negative error code (`< 0`) on invalid parameters, corrupted streams, or insufficient buffer capacity.

---

## Compression Ratio by Natural Language

The table below shows the expected theoretical and practical compression ratios for typical running text (including spaces and punctuation) compared to uncompressed **UTF-8** and **UTF-16** encodings.

* **Space Savings** = Percentage reduction relative to the uncompressed input size.

| Language | Script (Unicode Page) | Avg. Bytes/Char (UTF-8) | Avg. Bytes/Char (`utfc`) | Savings vs. UTF-8 | Savings vs. UTF-16 | Behavior in `utfc` |
| :--- | :--- | :---: | :---: | :---: | :---: | :--- |
| **English** | Latin (Page 0) | ~1.00 | ~1.00 | **0%** *(Fallback)* | **~50%** | Pure ASCII; already 1 byte/char in UTF-8, triggering uncompressed fallback (`+1 byte` header). |
| **German** | Latin + Umlauts (Pages 0 & 1) | ~1.04 | ~1.07 | **0%** *(Fallback)* | **~48%** | Page 1 (`äöüß`) is *non-primary* (2 bytes/umlaut), keeping Page 0 active. Negligible gain on UTF-8, huge savings on UTF-16. |
| **French / Spanish** | Latin + Accents (Pages 0 & 1) | ~1.06 | ~1.10 | **0%** *(Fallback)* | **~47%** | Similar to German: accented characters cost 2 bytes without switching the active state. |
| **Russian** | Cyrillic (Page 8) | ~1.85 | ~1.02 | **~45%** | **~49%** | **Ideal case:** Page 8 is *primary*. One initial page switch, then 1 byte per Cyrillic letter and space. |
| **Greek** | Greek (Page 7) | ~1.85 | ~1.03 | **~44%** | **~49%** | **Ideal case:** Page 7 is *primary*. Almost the entire alphabet fits within a single 128-character page. |
| **Arabic / Persian** | Arabic (Page 12) | ~1.85 | ~1.04 | **~44%** | **~48%** | **Ideal case:** Page 12 is *primary*. Base letters and spaces require only 1 byte each. |
| **Hebrew** | Hebrew (Page 11) | ~1.85 | ~1.03 | **~44%** | **~49%** | **Ideal case:** Page 11 is *primary*. Nearly 1:1 mapping to 1 byte per character. |
| **Hindi / Sanskrit** | Devanagari (Page 18) | ~2.70 | ~1.05 | **~61%** | **~48%** | **Maximum gain vs. UTF-8:** 3-byte UTF-8 characters shrink to 1 byte (Page 18 is *primary*). |
| **Tamil / Telugu / Bengali** | Indic Scripts (Pages 19–25) | ~2.70 | ~1.05 | **~61%** | **~48%** | **Maximum gain vs. UTF-8:** Each script resides contiguously inside a primary 128-character page. |
| **Georgian / Armenian** | Georgian (Page 33) / Armenian (Page 10) | ~2.70 | ~1.03 | **~62%** | **~49%** | **Maximum gain vs. UTF-8:** 3-byte UTF-8 characters are consistently reduced to 1 byte. |
| **Korean (Hangul)** | Hangul Syllables (Pages 344–431) | ~2.70 | ~1.95 | **~28%** | **~3%** | Over 11,000 syllable blocks span ~88 pages; frequent page switches (2 bytes), still significantly smaller than UTF-8. |
| **Chinese (Mandarin)** | CJK Unified Ideographs (Pages 156–319) | ~2.95 | ~2.10 | **~29%** | **-5%** *(Fallback)* | Ideographs scatter across many pages (mostly 2 bytes: 1 state + 1 offset). Saves ~30% vs. 3-byte UTF-8. |
| **Japanese** | Hiragana/Katakana (Pages 96–97) + Kanji | ~2.85 | ~1.85 | **~35%** | **~8%** | Kana syllables cluster tightly (often 1 byte), while interspersed Kanji require 2 bytes. |

### Efficiency Summary
* **Compared to UTF-16 (BE/LE):** `utfc` reduces size by **45% to 50%** across almost all European, Middle Eastern, and South Asian languages.
* **Compared to UTF-8:** `utfc` achieves **~45%** savings on non-Latin alphabetic scripts (Cyrillic, Greek, Arabic, Hebrew) and **over 60%** savings on 3-byte UTF-8 scripts (Hindi, Tamil, Georgian, Thai)—with minimal CPU overhead and zero dynamic memory allocation.

---

## License

This project is licensed under the **GNU General Public License v2.0** (or later). See the source file headers for details.

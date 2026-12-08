# utfc – UTF Compression

**utfc** ist eine leichtgewichtige, zustandsbasierte C-Bibliothek zur verlustfreien Kompression von Unicode-Texten (UTF-8, UTF-16BE und UTF-16LE). 

Anstatt auf komplexe Wörterbuch- oder Entropie-Kodierer (wie LZ77 oder Huffman) zu setzen, nutzt `utfc` die räumliche Lokalität von Unicode-Codepoints: Da natürliche Sprachen fast ausschließlich Zeichen aus einem eng begrenzten Unicode-Block (einer 128-Zeichen-„Page“) verwenden, merkt sich der Algorithmus die aktuelle Seite und kodiert nachfolgende Zeichen als kompakte 7-Bit-Offsets.

---

## Funktionsweise & Architektur

1. **Automatische Kodierungserkennung:** `UtfC` analysiert den Eingabepuffer und erkennt automatisch, ob gültiges UTF-8, UTF-16BE oder UTF-16LE vorliegt.
2. **Header- & Tail-Toleranz (`pre` / `post`):** Bis zu 264 Bytes Binärdaten am Anfang (`pre`) und bis zu 3 Bytes am Ende (`post`) eines Blocks (z. B. Netzwerk-Header, BOMs oder abgeschnittene Mehrbyte-Sequenzen) werden erkannt und unverändert durchgereicht.
3. **7-Bit-Page-Zustandsmaschine:**
   * Unicode-Codepoints (21 Bit) werden in drei 7-Bit-Segmente zerlegt.
   * Bleibt ein Zeichen auf der aktuell aktiven 128-Zeichen-Seite, wird nur **1 Byte** (`0xxxxxxx`) geschrieben.
   * **Primäre vs. Nicht-Primäre Seiten:** Über `UNICODE_PAGE_IS_PRIMARY` wird verhindert, dass einzelne Sonderzeichen oder Diakritika (z. B. Umlaute auf Seite 1 oder Interpunktion) den Hauptzustand der Sprache überschreiben.
   * **Whitespaces ohne Kontextwechsel:** Leerzeichen (`0x20`), Line Feed (`0x0A`) und Carriage Return (`0x0D`) werden direkt als 1 Byte kodiert, ohne den aktuellen Unicode-Seiten-Zustand zu verlassen.
4. **Inkompressibilitäts-Schutz:** Wird der komprimierte Stream größer als das Original (oder ist der Block ≤ 20 Bytes), bricht `UtfC` ab und speichert den Block mit einem `0x00`-Prefix unkomprimiert.
5. **Nachbrenner-Kompatibilität:** Das oberste Bit des Mode-Bytes sowie der Wert `0x7F` bleiben reserviert, um `utfc` nahtlos mit einer nachgeschalteten klassischen Textkompression (z. B. LZ- oder Huffman-Verfahren) kombinieren zu können.

---

## Integration & Build-Beispiel

Da `utfc` ohne externe Abhängigkeiten und ohne dynamische Speicherallokation (`malloc`) arbeitet, lässt sich die Bibliothek direkt in jedes C- oder C++-Projekt einkompilieren.

### Kompilieren mit GCC / Clang

```bash
gcc -O3 -Wall -Wextra -std=c11 main.c utfc.c -o utfc_demo
```

### Verwendungsbeispiel (`main.c`)

```c
#include <stdio.h>
#include <string.h>
#include "utfc.h"

int main(void) {
    // Beispieltext (Kyrillisch in UTF-8, ca. 66 Bytes)
    const char *text = "Привет, мир! Это тест сжатия текста в кодировке UTF-8.";
    int input_len = (int)strlen(text);

    uint8_t compressed[512];
    uint8_t decompressed[512];

    // 1. Komprimieren
    int comp_len = UtfC((uint8_cp)text, input_len, compressed, sizeof(compressed));
    if (comp_len < 0) {
        printf("Fehler bei Kompression: %d\n", comp_len);
        return 1;
    }

    // 2. Dekomprimieren
    int decomp_len = UtfD(compressed, comp_len, decompressed, sizeof(decompressed));
    if (decomp_len < 0) {
        printf("Fehler bei Dekompression: %d\n", decomp_len);
        return 1;
    }

    decompressed[decomp_len] = '\0';

    printf("Originalgröße:      %d Bytes\n", input_len);
    printf("Komprimierte Größe: %d Bytes\n", comp_len);
    printf("Ergebnis:           %s\n", decompressed);

    return 0;
}
```

---

## API-Referenz

```c
#include "utfc.h"

int UtfC(uint8_cp eingabe, int anzahl, uint8_p ausgabe, size_t max_speicher);
int UtfD(uint8_cp eingabe, int anzahl, uint8_p ausgabe, size_t max_speicher);
```

* **`eingabe` / `anzahl`**: Zeiger auf den Eingabepuffer und dessen Länge in Bytes.
* **`ausgabe` / `max_speicher`**: Zielpuffer und dessen Kapazität (muss mindestens 300 Bytes betragen).
* **Rückgabewert**: Bei Erfolg die Anzahl der geschriebenen Bytes (`> 0`), bei Fehlern oder zu kleinem Zielpuffer ein negativer Fehlercode (`< 0`).

---

## Kompressionsgrad nach natürlicher Sprache

Die folgende Tabelle zeigt den theoretischen und praktischen Kompressionsgrad für typische Fließtexte (inklusive Leerzeichen und Interpunktion) im Vergleich zur unkomprimierten **UTF-8**- und **UTF-16**-Kodierung.

* **Ersparnis** = Reduktion der Dateigröße in Prozent ($1 - \frac{\text{Ausgabegröße}}{\text{Originalgröße}}$)

| Sprache | Schriftsystem (Unicode-Page) | Ø Bytes/Zeichen (UTF-8) | Ø Bytes/Zeichen (`utfc`) | Ersparnis vs. UTF-8 | Ersparnis vs. UTF-16 | Charakteristik im Algorithmus |
| :--- | :--- | :---: | :---: | :---: | :---: | :--- |
| **Englisch** | Latein (Page 0) | ~1,00 | ~1,00 | **0 %** *(Fallback)* | **~50 %** | Reines ASCII; in UTF-8 bereits 1 Byte/Zeichen, daher Fallback auf unkomprimiert (`+1 Byte` Header). |
| **Deutsch** | Latein + Umlaute (Page 0 & 1) | ~1,04 | ~1,07 | **0 %** *(Fallback)* | **~48 %** | Page 1 (`äöüß`) ist *nicht-primär* (2 Bytes/Umlaut), Page 0 bleibt aktiv. Bei UTF-8 kaum Gewinn, bei UTF-16 enorme Ersparnis. |
| **Französisch / Spanisch** | Latein + Akzente (Page 0 & 1) | ~1,06 | ~1,10 | **0 %** *(Fallback)* | **~47 %** | Ähnlich wie Deutsch: Akzentzeichen kosten 2 Bytes ohne Zustandswechsel. |
| **Russisch** | Kyrillisch (Page 8) | ~1,85 | ~1,02 | **~45 %** | **~49 %** | **Idealfall:** Page 8 ist *primär*. Einmaliger Wechsel auf Page 8, danach jedes kyrillische Zeichen & Leerzeichen nur 1 Byte. |
| **Griechisch** | Griechisch (Page 7) | ~1,85 | ~1,03 | **~44 %** | **~49 %** | **Idealfall:** Page 7 ist *primär*. Fast alle Buchstaben in einer 128-Byte-Page. |
| **Arabisch / Persisch** | Arabisch (Page 12) | ~1,85 | ~1,04 | **~44 %** | **~48 %** | **Idealfall:** Page 12 ist *primär*. Basisbuchstaben und Leerzeichen benötigen nur 1 Byte. |
| **Hebräisch** | Hebräisch (Page 11) | ~1,85 | ~1,03 | **~44 %** | **~49 %** | **Idealfall:** Page 11 ist *primär*. Nahezu 1:1-Abbildung auf 1 Byte pro Zeichen. |
| **Hindi / Sanskrit** | Devanagari (Page 18) | ~2,70 | ~1,05 | **~61 %** | **~48 %** | **Maximaler Gewinn vs. UTF-8:** 3-Byte-UTF-8-Zeichen schrumpfen auf 1 Byte (Page 18 ist *primär*). |
| **Tamil / Telugu / Bengali** | Indische Schriften (Page 19–25) | ~2,70 | ~1,05 | **~61 %** | **~48 %** | **Maximaler Gewinn vs. UTF-8:** Jede Schrift liegt geschlossen in einer primären 128-Zeichen-Page. |
| **Georgisch / Armenisch** | Georgisch (Page 33) / Armenisch (Page 10) | ~2,70 | ~1,03 | **~62 %** | **~49 %** | **Maximaler Gewinn vs. UTF-8:** 3-Byte-UTF-8-Zeichen werden dauerhaft auf 1 Byte reduziert. |
| **Koreanisch (Hangul)** | Hangul-Silben (Pages 344–431) | ~2,70 | ~1,95 | **~28 %** | **~3 %** | Über 11.000 Silbenblöcke auf ~88 Pages verteilt; häufige Page-Wechsel (2 Bytes), aber immer noch deutlich kleiner als UTF-8. |
| **Chinesisch (Mandarin)** | CJK Unified Ideographs (Pages 156–319) | ~2,95 | ~2,10 | **~29 %** | **-5 %** *(Fallback)* | Zeichen streuen über viele Pages (meist 2 Bytes: 1 State + 1 Offset). Gegenüber UTF-8 (~3 Bytes) ca. 30 % Ersparnis. |
| **Japanisch** | Hiragana/Katakana (Pages 96–97) + Kanji | ~2,85 | ~1,85 | **~35 %** | **~8 %** | Hiragana & Katakana liegen eng beieinander (oft 1 Byte), eingestreute Kanji benötigen 2 Bytes. |

### Fazit zur Effizienz
* **Gegenüber UTF-16 (BE/LE)** spart `utfc` bei fast allen europäischen, nahöstlichen und südasiatischen Sprachen **45 % bis 50 %** Speicherplatz ein.
* **Gegenüber UTF-8** erzielt `utfc` bei nicht-lateinischen Alphabetschriften (Kyrillisch, Griechisch, Arabisch, Hebräisch) **~45 %** und bei 3-Byte-UTF-8-Schriften (Hindi, Tamil, Georgisch, Thai) über **60 %** Kompressionsgewinn – bei minimalem CPU- und Speicherbedarf (Zero-Allocation).

---

## Lizenz

Dieses Projekt steht unter der **GNU General Public License v2.0** (oder neuer). Siehe Dateiheader für Details.

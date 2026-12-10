/*
 * utfc - UTF Compression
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





#include <stdint.h> // Für uint8_t (garantiert 8-Bit unsigned)
#include <stddef.h> // Für size_t
#include <string.h>

#include "utfc.h"


static const uint8_t UNICODE_PAGE_IS_PRIMARY[32] = {
    1, 0, 0, 0, 0, 0, 0, 1, // Seiten  0 -  7 (ASCII .. Griechisch)
    1, 0, 1, 1, 1, 0, 1, 1, // Seiten  8 - 15 (Kyrillisch .. N'Ko)
    1, 0, 1, 1, 1, 1, 1, 1, // Seiten 16 - 23 (Samaritanisch .. Tamil)
    1, 1, 1, 1, 1, 1, 1, 1  // Seiten 24 - 31 (Telugu .. Tibetisch)
};


const int utf8_mode = 0 ;
const int utf16BE_mode = 1 ;
const int utf16LE_mode = 2 ;
const int maxecode = 2 ;
const int maxoffset = 264 ; // Variable ist durch den Wertebereich eines Bytes für Header Länge begrenzt und darf nicht erhöht werden!
          

/**
 * Prüft ab 'wo' maximal 'anzahl' Bytes auf gültiges UTF-8 (reine Zeigerarithmetik).
 * Gibt die Anzahl der gültig kodierten Bytes vom Anfang an zurück.
 */
static int test_utf8(uint8_cp wo, uint8_cp end) {
    if (!wo) {
        return 0;
    }

    uint8_cp p = wo;

    while (p < end) {
        uint8_t b0 = *p;

        // 1-Byte Sequenz (ASCII: 0xxxxxxx)
        if (b0 <= 0x7F) {
            p += 1;
        }
        // 2-Byte Sequenz (110xxxxx 10xxxxxx)
        else if (b0 >= 0xC2 && b0 <= 0xDF) {
            if (end - p < 2) break;
            uint8_t b1 = *(p + 1);
            if ((b1 & 0xC0) != 0x80) break;
            p += 2;
        }
        // 3-Byte Sequenz (1110xxxx 10xxxxxx 10xxxxxx)
        else if (b0 >= 0xE0 && b0 <= 0xEF) {
            if (end - p < 3) break;
            uint8_t b1 = *(p + 1);
            uint8_t b2 = *(p + 2);
            if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) break;
            if (b0 == 0xE0 && b1 < 0xA0) break; // Overlong-Schutz
            if (b0 == 0xED && b1 >= 0xA0) break; // Surrogate-Verbot
            p += 3;
        }
        // 4-Byte Sequenz (11110xxx 10xxxxxx 10xxxxxx 10xxxxxx)
        else if (b0 >= 0xF0 && b0 <= 0xF4) {
            if (end - p < 4) break;
            uint8_t b1 = *(p + 1);
            uint8_t b2 = *(p + 2);
            uint8_t b3 = *(p + 3);
            if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 || (b3 & 0xC0) != 0x80) break;
            if (b0 == 0xF0 && b1 < 0x90) break; // Overlong-Schutz
            if (b0 == 0xF4 && b1 > 0x8F) break; // > U+10FFFF
            p += 4;
        }
        // Ungültiges Startbyte
        else {
            break;
        }
    }

    return (int)(p - wo);
}

/**
 * Prüft ab 'wo' maximal 'anzahl' Bytes auf gültiges UTF-16 Big Endian.
 * Gibt die Anzahl der gültig kodierten Bytes vom Anfang an zurück.
 */
static int test_utf16BE(uint8_cp wo, uint8_cp end) {
    if (!wo) {
        return 0;
    }

    uint8_cp p = wo;

    while (end - p >= 2) {
        uint16_t u1 = ((uint16_t)*p << 8) | (uint16_t)*(p + 1);

        // Standard-BMP Zeichen (kein Surrogate)
        if (u1 < 0xD800 || u1 > 0xDFFF) {
            p += 2;
        }
        // High-Surrogate (0xD800..0xDBFF) benötigt Low-Surrogate
        else if (u1 >= 0xD800 && u1 <= 0xDBFF) {
            if (end - p < 4) break;
            uint16_t u2 = ((uint16_t)*(p + 2) << 8) | (uint16_t)*(p + 3);
            if (u2 < 0xDC00 || u2 > 0xDFFF) break;
            p += 4;
        }
        // Isoliertes Low-Surrogate ist ungültig
        else {
            break;
        }
    }

    return (int)(p - wo);
}

/**
 * Prüft ab 'wo' maximal 'anzahl' Bytes auf gültiges UTF-16 Little Endian.
 * Gibt die Anzahl der gültig kodierten Bytes vom Anfang an zurück.
 */
static int test_utf16LE(uint8_cp wo, uint8_cp end) {
    if (!wo) {
        return 0;
    }

    uint8_cp p = wo;

    while (end - p >= 2) {
        uint16_t u1 = (uint16_t)*p | ((uint16_t)*(p + 1) << 8);

        // Standard-BMP Zeichen (kein Surrogate)
        if (u1 < 0xD800 || u1 > 0xDFFF) {
            p += 2;
        }
        // High-Surrogate (0xD800..0xDBFF) benötigt Low-Surrogate
        else if (u1 >= 0xD800 && u1 <= 0xDBFF) {
            if (end - p < 4) break;
            uint16_t u2 = (uint16_t)*(p + 2) | ((uint16_t)*(p + 3) << 8);
            if (u2 < 0xDC00 || u2 > 0xDFFF) break;
            p += 4;
        }
        // Isoliertes Low-Surrogate ist ungültig
        else {
            break;
        }
    }

    return (int)(p - wo);
}
   

// 1. UTF-8 Codepoint laden
static int Lade_Zeichen_utf8(uint8_cp *wo) {
    uint8_t b0 = *(*wo)++;

    if (b0 < 0x80) {
        return b0;
    }
    if ((b0 & 0xE0) == 0xC0) {
        return ((b0 & 0x1F) << 6) | (*(*wo)++ & 0x3F);
    }
    if ((b0 & 0xF0) == 0xE0) {
        int temp = ((b0 & 0x0F) << 12) | ((*(*wo)++ & 0x3F) << 6) ;
        return temp | (*(*wo)++ & 0x3F) ;
    }
    int temp = ((b0 & 0x07) << 18) | ((*(*wo)++ & 0x3F) << 12) ;
        temp |= ((*(*wo)++ & 0x3F) << 6) ;
    return temp | (*(*wo)++ & 0x3F);
}

// 2. UTF-16 Big Endian Codepoint laden
static int Lade_Zeichen_utf16BE(uint8_cp *wo) {
    uint16_t w1 = *(*wo)++ << 8 ;
    w1 |= *(*wo)++ ;

    if (w1 >= 0xD800 && w1 <= 0xDBFF) {
        uint16_t w2 = *(*wo)++ << 8 ;
        w2 |= *(*wo)++ ;
        return 0x10000 + (((w1 - 0xD800) << 10) | (w2 - 0xDC00));
    }
    return w1;
}

// 3. UTF-16 Little Endian Codepoint laden
static int Lade_Zeichen_utf16LE(uint8_cp *wo) {
    uint16_t w1 = *(*wo)++ ;
    w1 |= *(*wo)++ << 8 ;

    if (w1 >= 0xD800 && w1 <= 0xDBFF) {
        uint16_t w2 = *(*wo)++ ;
        w2 |= *(*wo)++ << 8 ;
        return 0x10000 + (((w1 - 0xD800) << 10) | (w2 - 0xDC00));
    }
    return w1;
}
  
int UtfC_Compress(uint8_cp eingabe, int anzahl, uint8_p ausgabe, size_t max_speicher) {
/* 
 *  >0 Anzahl der Ergebnisbytes 
 *  <0 insufficient storage 
 */
    if (!eingabe || !ausgabe) return -7;    
    if (max_speicher < 300) return -2 ; // Verarschen kann ich mich schon selber ………
    if (anzahl <= 0) return -1 ;
    if (anzahl > 20) { // Soll sich lohnen , nutzt nur was wenn mehrere Zeichen im Block
        int best_anz_UTF_bytes = 0 ;
        int best_external_code = 0 ;
        int best_pre = 0 ;
        int best_post = 0 ;
        uint8_cp limit = eingabe + anzahl ;
    
        for (int external_code=0 ; (external_code<=maxecode) && !best_anz_UTF_bytes; external_code++ )
        {
            int (*test)(uint8_cp wo, uint8_cp limit) ;
            switch (external_code) {
                case utf8_mode: test = &test_utf8 ; break ;
                case utf16BE_mode : test = &test_utf16BE ; break ;
                case utf16LE_mode : test = &test_utf16LE ; break ;
            } ;
            int hilfsmaxoffset = maxoffset > anzahl-1 ? anzahl-1 : maxoffset ;
            for (int offset = 0 ; offset <= hilfsmaxoffset ; offset++ ) {
                uint8_cp lesezeiger = eingabe + offset;
                int anz_UTF_bytes = test(lesezeiger,limit) ;
                if (anz_UTF_bytes >= (int)(limit-lesezeiger)-3) {
                    best_anz_UTF_bytes = anz_UTF_bytes ; 
                    best_external_code = external_code ;
                    best_pre = offset ;
                    best_post = (int)(limit - (lesezeiger + best_anz_UTF_bytes));
                    break ;
                } ;
                if (anz_UTF_bytes > maxoffset) break ;
            } ;
        } ;
        if (best_anz_UTF_bytes) {
            int (*quelle)(uint8_cp *wo) ;
            switch (best_external_code) {
                case utf8_mode: quelle = &Lade_Zeichen_utf8 ; break ;
                case utf16BE_mode : quelle = &Lade_Zeichen_utf16BE ; break ;
                case utf16LE_mode : quelle = &Lade_Zeichen_utf16LE ; break ;
                default : return -8 ;
            } ;
            uint8_p SchreibZeiger = ausgabe ;
            uint8_p SchreibLimit = ausgabe + max_speicher - best_post ;
            uint8_cp leselimit = eingabe + anzahl - best_post ;
            do {
                int mode = 1 ;
                mode += best_external_code ;   // 0 <= best_external_code <= 2 ……… maxval = 3
                mode += 3 * ((best_pre >= 9) ? 9 : best_pre) ; // 0 <= x <= 9 ……… maxval = 30 
                mode += 30 * best_post ; // 0 <= best_post <= 3 ……… maxval = 120 ……… muss < 127 sein ……… past so weit 
                /*
                 *  Die Werte >= 0x7F dürfen nicht auftreten damit eine nachfolgende Text kompression kodiert werden kann
                 */
                *SchreibZeiger++ = (uint8_t) mode ;
                if (best_pre >= 9) {
                    *SchreibZeiger++ = (uint8_t) (best_pre - 9) ;
                } ;
            } while(0);
            uint8_cp lesezeiger = eingabe;
            while (best_pre--) {
                *SchreibZeiger++ = *lesezeiger++ ;
            } ;
            do {
                int ok = 1 ;
                uint8_cp hilfslimit = ausgabe + anzahl - (size_t) best_post ;
                if (hilfslimit > SchreibLimit) hilfslimit = SchreibLimit ;
                int Zustand = 0 ; // unteren 7 bits sind 0
                int Zeichen ;
                while (lesezeiger < leselimit) {
                    Zeichen = quelle(&lesezeiger) ;
                    int exeption = ((Zeichen == 0x20) || (Zeichen == 0x0A) || (Zeichen == 0x0D)) ;
                    if (exeption) {
                         if (SchreibZeiger >= hilfslimit) {ok = 0 ; break ; } ;
                        *SchreibZeiger++ = (uint8_t) Zeichen  ;                       
                    } else {
                        int exeption2 = (((Zeichen & 0x7f) == 0x20) || ((Zeichen & 0x7f) == 0x0A) || ((Zeichen & 0x7f) == 0x0D)) ;
                        if ((Zeichen & 0x1FC000) != (Zustand & 0x1FC000)) {
                            if (SchreibZeiger >= hilfslimit) {ok = 0 ; break ; } ;
                            *SchreibZeiger++ = (uint8_t)(((Zeichen >> 14) & 0x00007F) | 0x000080)  ;
                        } ;
                        if  (exeption2 || ((Zeichen & 0x1FFF80) != Zustand)) {  // Wenn das vohrige if true war dann ist diese if auch true weil mehr bits abgefragt werden 
                            if (SchreibZeiger >= hilfslimit) {ok = 0 ; break ; } ;
                            *SchreibZeiger++ = (uint8_t)(((Zeichen >> 7) & 0x00007F) | 0x000080)  ;
                        } ;
                        if (SchreibZeiger >= hilfslimit) {ok = 0 ; break ; } ;
                        *SchreibZeiger++ = (uint8_t)(Zeichen & 0x00007F) ;
                        if (!exeption) {
                            int page = Zeichen >> 7 ;
                            if (((size_t)page >= (sizeof(UNICODE_PAGE_IS_PRIMARY) / sizeof(UNICODE_PAGE_IS_PRIMARY[0]))) || (1 == UNICODE_PAGE_IS_PRIMARY[page])) {
                                Zustand = Zeichen & 0x1FFF80 ; // Unteren 7 Bits sind immer 0
                            } ;
                        } ;
                    } ;
                } ;
                if  (ok && (lesezeiger == leselimit) && (SchreibZeiger <= SchreibLimit)) {
                    while (best_post--) {
                        *SchreibZeiger++ = *lesezeiger++ ;
                    } ;
                    return (int) (SchreibZeiger - ausgabe) ;
                } ;
            } while(0) ;
        } ;
    } ;
    if ((size_t)anzahl < max_speicher) {
        *ausgabe++ = 0 ;
        memcpy(ausgabe, eingabe, (size_t)anzahl);
        return ++anzahl ;
    } ;
    return -1  ;
} ;


static int Push_Utf8 (uint8_p *wo, uint8_p limit, int ZeichenNo) {
        
    if (ZeichenNo < 0) return -0x8000000 ;
    if (ZeichenNo <= 0x7F) {
        // 1-Byte-Sequenz (ASCII): 0xxxxxxx
        if (*wo >= limit) return -1 ;
        *(*wo)++ = (uint8_t) ZeichenNo ;
        return 1;
    } 
    else if (ZeichenNo <= 0x7FF) {
        // 2-Byte-Sequenz: 110xxxxx 10xxxxxx
       if (*wo+1 >= limit) return -2 ;
       *(*wo)++ = (uint8_t) (0xC0 | (ZeichenNo >> 6));
       *(*wo)++ = (uint8_t) (0x80 | (ZeichenNo & 0x3F));
        return 2;
    } 
    else if (ZeichenNo <= 0xFFFF) {
        // UTF-16 Surrogates (0xD800–0xDFFF) sind in UTF-8 ungültig
        if (ZeichenNo >= 0xD800 && ZeichenNo <= 0xDFFF) return -0x800001;
        // 3-Byte-Sequenz: 1110xxxx 10xxxxxx 10xxxxxx
        if (*wo+2 >= limit) return -3 ;
        *(*wo)++ = (uint8_t) (0xE0 | (ZeichenNo >> 12));
        *(*wo)++ = (uint8_t) (0x80 | ((ZeichenNo >> 6) & 0x3F));
        *(*wo)++ = (uint8_t) (0x80 | (ZeichenNo & 0x3F));
        return 3;
    } 
    else if (ZeichenNo <= 0x10FFFF) {
        // 3-Byte-Sequenz: 1110xxxx 10xxxxxx 10xxxxxx
        // 4-Byte-Sequenz: 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx
        if (*wo+3 >= limit) return -4 ;
        *(*wo)++ = (uint8_t) (0xF0 | (ZeichenNo >> 18));
        *(*wo)++ = (uint8_t) (0x80 | ((ZeichenNo >> 12) & 0x3F));
        *(*wo)++ = (uint8_t) (0x80 | ((ZeichenNo >> 6) & 0x3F));
        *(*wo)++ = (uint8_t) (0x80 | (ZeichenNo & 0x3F));
        return 4;
    } 
    else return -0x8000002 ;
}

static int Push_Utf16BE (uint8_p *wo, uint8_p limit, int ZeichenNo) {
        
    if (ZeichenNo < 0) return -0x8000000 ;
    if (ZeichenNo >= 0xD800 && ZeichenNo <= 0xDFFF) return -0x800001;
    if (ZeichenNo > 0x10FFFF) return -0x800002;
    
    if (ZeichenNo < 0x10000) {
        if (*wo+1 >= limit) return -2 ;
        *(*wo)++ = (uint8_t) ((ZeichenNo >> 8) & 0xFF);
        *(*wo)++ = (uint8_t)  (ZeichenNo & 0xFF);
        return 2;
    } else {
        ZeichenNo -= 0x10000 ;
        if (*wo+3 >= limit) return -4 ;
        int high = (0xD800 | (ZeichenNo >> 10));    // Obere 10 Bits
        int low  = (0xDC00 | (ZeichenNo & 0x3FF));  // Untere 10 Bits
        *(*wo)++ = (uint8_t) ((high >> 8) & 0xFF);
        *(*wo)++ = (uint8_t)  (high & 0xFF);
        *(*wo)++ = (uint8_t) ((low >> 8) & 0xFF);
        *(*wo)++ = (uint8_t)  (low & 0xFF);
        return 4;
    }
}

static int Push_Utf16LE (uint8_p *wo, uint8_p limit, int ZeichenNo) {
        
    if (ZeichenNo < 0) return -0x8000000 ;
    if (ZeichenNo >= 0xD800 && ZeichenNo <= 0xDFFF) return -0x800001;
    if (ZeichenNo > 0x10FFFF) return -0x800002;
    
    if (ZeichenNo < 0x10000) {
        if (*wo+1 >= limit) return -2 ;
        *(*wo)++ = (uint8_t)  (ZeichenNo & 0xFF);
        *(*wo)++ = (uint8_t) ((ZeichenNo >> 8) & 0xFF);
        return 2;
    } else {
        ZeichenNo -= 0x10000 ;
        if (*wo+3 >= limit) return -4 ;
        int high = (0xD800 | (ZeichenNo >> 10));    // Obere 10 Bits
        int low  = (0xDC00 | (ZeichenNo & 0x3FF));  // Untere 10 Bits
        *(*wo)++ = (uint8_t)  (high & 0xFF);
        *(*wo)++ = (uint8_t) ((high >> 8) & 0xFF);
        *(*wo)++ = (uint8_t)  (low & 0xFF);
        *(*wo)++ = (uint8_t) ((low >> 8) & 0xFF);
        return 4;
    }
}

static int Lade_Zeichen_Compressed (uint8_cp *wo, uint8_cp limit, int *Zustand ) {
    int mask = 0 ;
    int value = 0 ;
    int oldZustand = *Zustand ;
    if (*wo >= limit) return -11 ;
    int abort = 2 ;
    while (**wo & 0x80) {
        if (!abort--) return -13 ;
        mask <<= 7 ;
        mask |= 0x7F ;
        value <<= 7 ;
        value |= (int) (0x7F & *(*wo)++) ;
        if (*wo >= limit) return -12 ;
    } ;
    if (mask) {
        mask <<= 7 ;
        value <<= 7 ;
        *Zustand &= ~mask ;
        *Zustand |= value ;
    } ;
    int Zeichen = (int) *(*wo)++ ;
    if (mask) {
        Zeichen |= *Zustand ;
        int page = Zeichen >> 7 ;
        if (((size_t)page < (sizeof(UNICODE_PAGE_IS_PRIMARY) / sizeof(UNICODE_PAGE_IS_PRIMARY[0])) ) && (0 == UNICODE_PAGE_IS_PRIMARY[page])) {
            *Zustand = oldZustand ;
        } ;
    } else if ((Zeichen != 0x0D) && (Zeichen != 0x0A) && (Zeichen != 0x20)) {
        Zeichen |= *Zustand ;
    } ;        
    return Zeichen ;
} ;
        

int UtfC_Decompress(uint8_cp eingabe, int anzahl, uint8_p ausgabe, size_t max_speicher) {
/*
 *  Anzahl der Dekomprimierten Bytes 
 *  <0 insufficient storage 
 */
     if (!eingabe || !ausgabe) return -7;    
     uint8_p startpunkt = ausgabe ;
     if (anzahl <= 1) return -1 ;
     uint8_cp limit = eingabe + anzahl ;
     if (max_speicher < 300) return -3 ;
     int mode = 0x7F & *eingabe++ ; // Oberstes Bit und 0x7F sind reserviert für einen Nachbrenner ……… 
     anzahl -- ;
     if (!mode) {
         if (max_speicher < (size_t)anzahl) return -6 ;
         memcpy(ausgabe, eingabe, (size_t)anzahl);
         return anzahl ;
     } ;
     mode -- ;
    
     int typ = mode % 3 ;
     mode /= 3 ;
     
     int pre = (mode % 10);
     int post = (mode / 10);
     if (pre == 9)
     {
          if (anzahl-- < 1) return -1 ;
          pre += (int) *eingabe++ ;
     } ;
     if (anzahl < post + pre) return -2 ; // Wenn weniger Daten als head und tail zusammen dann passt was definitiv nicht 
     while (pre--)
     {
         if (!max_speicher--) return -4 ;
         *ausgabe++ = *eingabe++ ;
         anzahl -- ;
     } ;
     if (max_speicher < (size_t)post) return -5 ;
     uint8_p speicherende = ausgabe + max_speicher - post ;
     limit -= post ;
    
     int (*senke) (uint8_p *wo, uint8_p limit, int ZeichenNo) ; 
     switch (typ) {
         case utf8_mode : senke = &Push_Utf8 ; break ;
         case utf16BE_mode : senke = &Push_Utf16BE ; break ;
         case utf16LE_mode : senke = &Push_Utf16LE ; break ;
         default : return -8 ;
     } ;
         
     int Zustand = 0 ;
     int Zeichen ;
     int ok ;
     while (eingabe < limit)
     {
        if (0 > (Zeichen = Lade_Zeichen_Compressed (&eingabe, limit, &Zustand ))) {
            return Zeichen ;
        }
        if (0 > (ok = senke(&ausgabe, speicherende, Zeichen))) {
            return ok ;
        } ;
     } ;
      while (post--)
     {
        *ausgabe++ = *eingabe++ ;
     } ;
     return (int)(ausgabe-startpunkt) ;
}    
    


/*
 * utfc - UTF Compression by recoding to a more effektive encoding.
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


#ifndef UtfC_H
#define UtfC_H

#include <stdint.h> // Für uint8_t (garantiert 8-Bit unsigned)
#include <stddef.h> // Für size_t

#ifndef HCHS_types
#define HCHS_types
typedef uint8_t* uint8_p;
typedef const uint8_t* uint8_cp;
#endif

int UtfC_Compress(uint8_cp eingabe, int anzahl, uint8_p ausgabe, size_t max_speicher);
/* 
 *  >0 Anzahl der Ergebnisbytes 
 *  <0 insufficient storage 
 */


int UtfC_Decompress(uint8_cp eingabe, int anzahl, uint8_p ausgabe, size_t max_speicher);
/*
 *  Anzahl der Dekomprimierten Bytes 
 *  <0 insufficient storage 
 */



#endif // UtfC_H



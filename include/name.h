// An elf's name, kept to what the screen's font can draw: plain letters, digits and punctuation (bytes 32..126 without
// " and \), no spaces at the start or end, at most max of them. Used for his own name (look.h) and for the names other
// doors send by radio (radio.h), so both follow the same rule. Pure: the PC test programs use it too.
#pragma once

// dst gets room for max + 1 bytes; src is read up to its zero or srcMax bytes. False if anything had to change.
inline bool cleanName(char *dst, const char *src, int srcMax, int max) {
  int n = 0, i = 0; bool same = true;
  while (i < srcMax && src[i] == ' ') i++;
  for (; i < srcMax && src[i] && n < max; i++) {
    const unsigned char c = (unsigned char)src[i];
    if (c >= 32 && c <= 126 && c != '"' && c != '\\') dst[n++] = (char)c; else same = false;
  }
  if (i < srcMax && src[i]) same = false;
  while (n > 0 && dst[n - 1] == ' ') n--;                          // no spaces at the end
  dst[n] = 0; return same;
}

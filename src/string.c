/* string.c - String utility implementations */
#include "string.h"

size_t strlen(const char* str) {
    size_t len = 0;
    while (str[len]) {
        len++;
    }
    return len;
}

int strcmp(const char* str1, const char* str2) {
    while (*str1 && (*str1 == *str2)) {
        str1++;
        str2++;
    }
    return *(unsigned char*)str1 - *(unsigned char*)str2;
}

char* strcpy(char* dest, const char* src) {
    char* original_dest = dest;
    while ((*dest++ = *src++));
    return original_dest;
}
/* Convert a non-negative decimal string to int. Returns -1 if it is not a number. */
int str_to_int(const char* str) {
    if (*str == '\0') {
        return -1;
    }
    int value = 0;
    while (*str) {
        if (*str < '0' || *str > '9' || value > 100000000) {
            return -1;
        }
        value = value * 10 + (*str - '0');
        str++;
    }
    return value;
}

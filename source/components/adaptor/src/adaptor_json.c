// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_json.c
//      Purpose :   A small JSON reader, for the catalogue and the news
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Reads JSON into a tree of nodes. Strings are unescaped ; \uXXXX outside ASCII becomes
//      '?', as the NABU has only ASCII. Numbers are kept as text. The whole tree is freed
//      with JSONFree.
//

#include "adaptor_local.h"

static const char *p;                                                               // Where it is reading.

static void _Space(void) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
}

static JSONNODE *_New(JSONTYPE type) {
    JSONNODE *n = calloc(1,sizeof(JSONNODE));
    if (n != NULL) n->type = type;
    return n;
}

/**
 * @brief      Read a string (p is at its opening quote).
 */
static char *_String(void) {
    const char *start = ++p;
    int length = 0;
    while (*p != '"' && *p != '\0') {                                               // Its length, at most.
        if (*p == '\\' && p[1] != '\0') p++;
        p++;length++;
    }
    char *s = malloc(length + 1),*d = s;
    if (s == NULL) return NULL;
    for (p = start;*p != '"' && *p != '\0';p++) {
        char c = *p;
        if (c == '\\' && p[1] != '\0') {
            c = *++p;
            switch (c) {
                case 'n': c = '\n';break;
                case 'r': c = '\r';break;
                case 't': c = '\t';break;
                case 'b': c = '\b';break;
                case 'f': c = '\f';break;
                case 'u': {
                    unsigned v = 0;
                    for (int i = 0;i < 4 && isxdigit((unsigned char)p[1]);i++) {
                        p++;v = v * 16 + (isdigit((unsigned char)*p) ? *p - '0' : (toupper((unsigned char)*p) - 'A' + 10));
                    }
                    c = (v >= 0x20 && v < 0x7F) ? (char)v : (v == 0x2019 || v == 0x2018) ? '\'' :
                                                            (v == 0x201C || v == 0x201D) ? '"' : '?';
                    break;
                }
            }
        } else if ((unsigned char)c >= 0x80) {                                      // UTF-8 : one ? a character.
            if (((unsigned char)c & 0xC0) == 0x80) continue;
            c = '?';
        }
        *d++ = c;
    }
    *d = '\0';
    if (*p == '"') p++;
    return s;
}

static JSONNODE *_Value(int depth) {
    _Space();
    if (depth > 32) return NULL;
    JSONNODE *n = NULL;
    if (*p == '{' || *p == '[') {
        bool object = (*p++ == '{');
        n = _New(object ? JSON_OBJECT : JSON_ARRAY);
        if (n == NULL) return NULL;
        JSONNODE **last = &n->child;
        _Space();
        while (*p != '\0' && *p != (object ? '}' : ']')) {
            char *key = NULL;
            if (object) {
                if (*p != '"') break;
                key = _String();_Space();
                if (*p == ':') p++;
            }
            JSONNODE *c = _Value(depth + 1);
            if (c == NULL) { free(key);break; }
            c->key = key;
            *last = c;last = &c->next;
            _Space();
            if (*p == ',') { p++;_Space(); }
        }
        if (*p != '\0') p++;
    } else if (*p == '"') {
        n = _New(JSON_STRING);
        if (n != NULL) n->text = _String();
    } else if (*p != '\0') {                                                        // Number, true, false, null
        const char *start = p;
        while (*p != '\0' && *p != ',' && *p != '}' && *p != ']' && !isspace((unsigned char)*p)) p++;
        n = _New(JSON_ATOM);
        if (n != NULL) {
            n->text = malloc(p - start + 1);
            if (n->text != NULL) { memcpy(n->text,start,p - start);n->text[p - start] = '\0'; }
        }
    }
    return n;
}

/**
 * @brief      Read JSON text (which must end with a '\0').
 */
JSONNODE *JSONParse(const char *text) {
    p = text;
    if ((uint8_t)p[0] == 0xEF && (uint8_t)p[1] == 0xBB && (uint8_t)p[2] == 0xBF) p += 3;   // UTF-8 mark
    return _Value(0);
}

void JSONFree(JSONNODE *n) {
    while (n != NULL) {
        JSONNODE *next = n->next;
        JSONFree(n->child);
        free(n->key);free(n->text);free(n);
        n = next;
    }
}

/**
 * @brief      An object's member.
 */
JSONNODE *JSONGet(JSONNODE *n,const char *key) {
    if (n == NULL) return NULL;
    for (JSONNODE *c = n->child;c != NULL;c = c->next) {
        if (c->key != NULL && strcmp(c->key,key) == 0) return c;
    }
    return NULL;
}

/**
 * @brief      An object's member's text ("" if it has none).
 */
const char *JSONText(JSONNODE *n,const char *key) {
    JSONNODE *c = JSONGet(n,key);
    return (c == NULL || c->text == NULL) ? "" : c->text;
}

#ifndef CROSSCC_UTILS_H
#define CROSSCC_UTILS_H

#include "support/cc_include.h"

#include <stdbool.h>

typedef struct
{
    char const * begin;
    char const * end;
} strspan_t;

/* case-insensitive strcmp() */
int stricmp( char const * lhs, char const * rhs );
/* case-insensitive strncmp() */
int strnicmp( char const * lhs, char const * rhs, size_t n );
/* case-insensitive numeric compare */
int strvicmp( char const * lhs, char const * rhs );
/* returns true if 'str' equals 'rhs', starts with 'prefix', or ends with 'suffix' */
bool str_eq( string const * str, char const * rhs );
bool str_starts_with( string const * str, char const * prefix );
bool str_ends_with( string const * str, char const * suffix );
bool str_ends_with_ci( string const * str, char const * suffix );

/* return pointer to last appearance of any character in c in span,
 * or NULL if none of the characters in c are found in c
 */
char const * strrpbrk( strspan_t * span, char const * c );

/* parse a positive base-10 integer from span.
 * sets *endp to the first non-digit character, or span->begin on failure.
 */
long spantol( strspan_t * span, char const ** endp );

/* trims trailing whitespace from str */
void rtrim_str( string * str );

/* returns pointer to the first non-whitespace character in s;
 * does not, actually, trim the string
 */
char const * ltrim( char const * s );
/* trims leading whitespace from str */
void ltrim_str( string * str );

/* splits a delimiter-separated list, and invokes a callback function
 * for each element. If the callback returns false, the loop terminates.
 * Returns the number of tokens processed.
 */
int foreach( char const * list, char const * delims, bool (*callback)( string *, void * ), void * userdata );

#endif

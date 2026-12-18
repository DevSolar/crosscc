#include "utils.h"

#include "support/solog.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>

int stricmp( char const * lhs, char const * rhs )
{
    SOLOG( TRACE, "stricmp( \"%s\", \"%s\" )", lhs ? lhs : "(null)", rhs ? rhs : "(null)" );

    if ( ! lhs || ! rhs )
    {
        SOLOG( WARN, "stricmp called with NULL pointer (lhs=%p, rhs=%p)", (void *)lhs, (void *)rhs );
    }

    while ( *lhs && ( tolower( (unsigned char)*lhs ) == tolower( (unsigned char)*rhs ) ) )
    {
        ++lhs;
        ++rhs;
    }

    return (unsigned char)tolower( (unsigned char)*lhs ) - (unsigned char)tolower( (unsigned char)*rhs );
}

int strnicmp( char const * lhs, char const * rhs, size_t n )
{
    SOLOG( TRACE, "strnicmp( \"%s\", \"%s\", %zu )", lhs ? lhs : "(null)", rhs ? rhs : "(null)", n );

    if ( ! lhs || ! rhs )
    {
        SOLOG( WARN, "strnicmp called with NULL pointer (lhs=%p, rhs=%p)", (void *)lhs, (void *)rhs );
    }

    while ( n && *lhs && ( tolower( (unsigned char)*lhs ) == tolower( (unsigned char)*rhs ) ) )
    {
        ++lhs;
        ++rhs;
        --n;
    }

    if ( n == 0 )
    {
        return 0;
    }
    else
    {
        return (unsigned char)tolower( (unsigned char)*lhs ) - (unsigned char)tolower( (unsigned char)*rhs );
    }
}

int strvicmp( char const * lhs, char const * rhs )
{
    SOLOG( TRACE, "strvicmp( \"%s\", \"%s\" )", lhs ? lhs : "(null)", rhs ? rhs : "(null)" );

    if ( ! lhs || ! rhs )
    {
        SOLOG( WARN, "strvicmp called with NULL pointer (lhs=%p, rhs=%p)", (void *)lhs, (void *)rhs );
    }

    for (;;)
    {
        while ( *lhs && ( tolower( (unsigned char)*lhs ) == tolower( (unsigned char)*rhs ) ) && ! isdigit( (unsigned char)*lhs ) )
        {
            ++lhs;
            ++rhs;
        }

        if ( isdigit( (unsigned char)*lhs ) && isdigit( (unsigned char)*rhs ) )
        {
            long lhv = strtol( lhs, (char **)&lhs, 10 );
            long rhv = strtol( rhs, (char **)&rhs, 10 );

            if ( lhv != rhv )
            {
                return ( lhv > rhv ) ? 1 : -1;
            }
        }
        else
        {
            return (unsigned char)tolower( (unsigned char)*lhs ) - (unsigned char)tolower( (unsigned char)*rhs );
        }
    }
}

static bool str_ends_with_impl( string const * str, char const * suffix, bool ci )
{
    size_t slen;
    size_t flen;
    char const * tail;

    if ( ! str || ! suffix )
    {
        return false;
    }

    slen = size( str );
    flen = strlen( suffix );

    if ( slen < flen )
    {
        return false;
    }

    tail = first( str ) + slen - flen;
    return ci ? ( stricmp( tail, suffix ) == 0 ) : ( strcmp( tail, suffix ) == 0 );
}

bool str_eq( string const * str, char const * rhs )
{
    if ( ! str || ! rhs )
    {
        return false;
    }

    return strcmp( first( str ), rhs ) == 0;
}

bool str_starts_with( string const * str, char const * prefix )
{
    size_t plen;

    if ( ! str || ! prefix )
    {
        return false;
    }

    plen = strlen( prefix );
    return size( str ) >= plen && strncmp( first( str ), prefix, plen ) == 0;
}

bool str_ends_with( string const * str, char const * suffix )
{
    return str_ends_with_impl( str, suffix, false );
}

bool str_ends_with_ci( string const * str, char const * suffix )
{
    return str_ends_with_impl( str, suffix, true );
}

char const * strrpbrk( strspan_t * span, char const * c )
{
    SOLOG( TRACE, "strrpbrk( %p, \"%s\" )", (void *)span, c ? c : "(null)" );

    if ( ! span || ! c )
    {
        SOLOG( WARN, "strrpbrk called with NULL argument (span=%p, c=%p)", (void *)span, (void *)c );
    }

    if ( span && span->begin && span->end && c && *c && ( span->end > span->begin ) )
    {
        char const * p = span->end - 1;

        while ( p >= span->begin )
        {
            if ( ( *p != '\0' ) && ( strchr( c, *p ) != NULL ) )
            {
                SOLOG( TRACE, "strrpbrk(...) -> %p", (void const *)p );
                return p;
            }

            --p;
        }
    }

    SOLOG( TRACE, "strrpbrk(...) -> NULL" );
    return NULL;
}

long spantol( strspan_t * span, char const ** endp )
{
    char const * p;
    char const * end;
    long rc = 0;
    long const limval = LONG_MAX / 10;
    int const limdigit = (int)( LONG_MAX % 10 );
    int digit = -1;

    SOLOG( TRACE, "spantol( %p, %p )", (void *)span, (void *)endp );

    if ( ! span || ! span->begin || ! span->end )
    {
        SOLOG( WARN, "spantol called with NULL argument (span=%p)", (void *)span );

        if ( endp != NULL )
        {
            *endp = ( span && span->begin ) ? span->begin : NULL;
        }

        return 0;
    }

    if ( span->begin > span->end )
    {
        SOLOG( WARN, "spantol called with invalid span (begin > end)" );

        if ( endp != NULL )
        {
            *endp = span->begin;
        }

        return 0;
    }

    p = span->begin;
    end = span->end;

    while ( ( p < end ) && isdigit( (unsigned char)*p ) )
    {
        digit = *p - '0';

        if ( ( rc < limval ) || ( ( rc == limval ) && ( digit <= limdigit ) ) )
        {
            rc = rc * 10 + digit;
            ++p;
        }
        else
        {
            errno = ERANGE;

            while ( ( p < end ) && isdigit( (unsigned char)*p ) )
            {
                ++p;
            }

            rc = LONG_MAX;
            break;
        }
    }

    if ( digit == -1 )
    {
        if ( endp != NULL )
        {
            *endp = span->begin;
        }

        return 0;
    }

    if ( endp != NULL )
    {
        *endp = p;
    }

    SOLOG( TRACE, "spantol(...) -> %ld", rc );
    return rc;
}

void rtrim_str( string * str )
{
    SOLOG( TRACE, "rtrim_str( \"%s\" )", str ? ( size( str ) > 0 ? first( str ) : "" ) : "(null)" );

    if ( str )
    {
        while ( size( str ) > 0 && isspace( (unsigned char)( *last( str ) ) ) )
        {
            erase( str, size( str ) - 1 );
        }
    }
}

char const * ltrim( char const * s )
{
    SOLOG( TRACE, "ltrim( \"%s\" )", s ? s : "(null)" );

    if ( s && *s )
    {
        while ( isspace( (unsigned char)*s ) )
        {
            ++s;
        }
    }

    return s;
}

void ltrim_str( string * str )
{
    SOLOG( TRACE, "ltrim_str( \"%s\" )", str ? ( size( str ) > 0 ? first( str ) : "" ) : "(null)" );

    if ( str && size( str ) > 0 )
    {
        char const * s = ltrim( first( str ) );
        size_t n = (size_t)( s - first( str ) );

        if ( n > 0 )
        {
            erase_n( str, 0, n );
        }
    }
}

int foreach( char const * list, char const * delims, bool (*callback)( string *, void * ), void * userdata )
{
    int count = 0;

    SOLOG( TRACE, "foreach( \"%s\", \"%s\", ... )", list ? list : "(null)", delims ? delims : "(null)" );

    if ( ! callback )
    {
        SOLOG( ERR, "foreach() called with (null) callback" );
        return -1;
    }

    if ( list && *list )
    {
        strspan_t span = { list, NULL };

        if ( ! delims )
        {
            SOLOG( ERR, "foreach() called with (null) delimiter list" );
            return -1;
        }

        while ( *span.begin )
        {
            /* skip leading delimiters */
            while ( *span.begin && strchr( delims, *span.begin ) != NULL )
            {
                ++span.begin;
            }

            if ( ! *span.begin )
            {
                break;
            }

            if ( *span.begin == '\'' || *span.begin == '"' )
            {
                /* quoted, loop till end quote */
                span.end = span.begin + 1;

                while ( *span.end && *span.end != *span.begin )
                {
                    ++span.end;
                }

                if ( *span.end )
                {
                    string token;
                    init( &token );
                    push_n( &token, span.begin + 1, (size_t)( span.end - span.begin ) - 1 );
                    span.begin = span.end + 1;

                    if ( strchr( delims, *span.begin ) == NULL )
                    {
                        SOLOG( ERR, "Partially quoted token in foreach(), token '%s'", first( &token ) );
                        cleanup( &token );
                        return -1;
                    }
                    else
                    {
                        bool cb_result;
                        SOLOG( TRACE, "foreach parsed quoted token '%s'", first( &token ) );
                        cb_result = callback( &token, userdata );
                        ++count;
                        cleanup( &token );

                        if ( ! cb_result )
                        {
                            SOLOG( TRACE, "callback returned false, breaking loop" );
                            break;
                        }
                    }
                }
                else
                {
                    SOLOG( ERR, "Unmatched quotes in foreach(), token %.*s", (int)( span.end - span.begin ) + 1, span.begin );
                    return -1;
                }
            }
            else
            {
                string token;
                bool cb_result;
                char quote = '\0';

                /* unquoted start (supporting mid-token quotes), loop till next delimiter */
                init( &token );
                span.end = span.begin;

                while ( *span.end )
                {
                    if ( quote != '\0' )
                    {
                        if ( *span.end == quote )
                        {
                            quote = '\0';
                        }
                        else
                        {
                            push( &token, *span.end );
                        }
                    }
                    else if ( *span.end == '\'' || *span.end == '"' )
                    {
                        quote = *span.end;
                    }
                    else if ( strchr( delims, *span.end ) != NULL )
                    {
                        break;
                    }
                    else
                    {
                        push( &token, *span.end );
                    }

                    ++span.end;
                }

                if ( quote != '\0' )
                {
                    SOLOG( ERR, "Unmatched quotes in foreach(), token '%s'", first( &token ) );
                    cleanup( &token );
                    return -1;
                }

                span.begin = span.end;
                SOLOG( TRACE, "foreach parsed token '%s'", first( &token ) );
                cb_result = callback( &token, userdata );
                ++count;
                cleanup( &token );

                if ( ! cb_result )
                {
                    SOLOG( TRACE, "callback returned false, breaking loop" );
                    break;
                }
            }
        }
    }
    else
    {
        SOLOG( TRACE, "foreach() list is empty or NULL" );
    }

    SOLOG( TRACE, "foreach() -> %d tokens processed", count );
    return count;
}

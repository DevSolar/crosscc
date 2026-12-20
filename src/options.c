#include "options.h"

#include "context.h"
#include "utils.h"

#include "support/solog.h"

#include <ctype.h>
#include <string.h>

static bool parse_bool( bool * dest, strspan_t span );
static bool parse_long( long * dest, strspan_t span );
static bool parse_string( string * dest, strspan_t span );

static bool parse_option( string * option, void * udata );

static string exe_basename( char const * path )
{
    string name;

    init( &name );

    if ( path && *path )
    {
        strspan_t span;
        char const * sep;
        char const * base;

        span.begin = path;
        span.end = path + strlen( path );
        sep = strrpbrk( &span, "/\\" );
        base = sep ? sep + 1 : path;

        push_fmt( &name, base );

        /* strip ".exe" case-insensitively (Windows) */
        if ( size( &name ) > 4 && str_ends_with_ci( &name, ".exe" ) )
        {
            erase_n( &name, size( &name ) - 4, 4 );
        }
    }

    return name;
}

bool parse_options( int argc, char * argv[] )
{
    /* Cannot rely on ready-made argv parsers like parg.h, as we need
     * to funnel all CrossCC options through -Wx,... and ignore all
     * other options -- generic argv parsers don't like that, so we
     * need to roll our own.
     */
    int i;

    if ( argc >= 1 && argv != NULL )
    {
        cleanup( &g_ctx.command );
        g_ctx.command = exe_basename( argv[0] );
        SOLOG( TRACE, "Command was '%s'", first( &g_ctx.command ) );

        if ( size( &g_ctx.command ) > 0 )
        {
            strspan_t span = { first( &g_ctx.command ), end( &g_ctx.command ) };
            char const * hyphen = strrpbrk( &span, "-" );

            if ( hyphen != NULL )
            {
                strspan_t target = { span.begin, hyphen };
                parse_string( &g_ctx.target, target );
                span.begin = hyphen + 1;
                SOLOG( TRACE, "Implicit target: '%s'", first( &g_ctx.target ) );
            }

            {
                size_t len = (size_t)( span.end - span.begin );

                if ( len == 7 && strncmp( span.begin, "crosscc", 7 ) == 0 )
                {
                    /* 'crosscc' has no implicit mode */
                }
                else if ( len >= 2 && strncmp( span.begin, "cr", 2 ) == 0 )
                {
                    span.begin += 2;
                    parse_string( &g_ctx.mode, span );
                    SOLOG( TRACE, "Implicit mode: '%s'", first( &g_ctx.mode ) );
                }
                else
                {
                    SOLOG( ERR, "Invalid command name '%s'", first( &g_ctx.command ) );
                    return false;
                }
            }
        }
    }

    if ( argc <= 1 || argv == NULL )
    {
        SOLOG( ERR, "No command line arguments to parse." );
        return true;
    }

    if ( argc == 2 && argv[1] != NULL &&
         size( &g_ctx.target ) == 0 && size( &g_ctx.mode ) == 0 )
    {
        if ( strcmp( argv[1], "-h" ) == 0 || strcmp( argv[1], "--help" ) == 0 )
        {
            g_ctx.help = true;
            return true;
        }

        if ( strcmp( argv[1], "-v" ) == 0 || strcmp( argv[1], "--version" ) == 0 )
        {
            g_ctx.version = true;
            return true;
        }
    }

    SOLOG( TRACE, "Parsing %d command line options", argc - 1 );

    for ( i = 1; i < argc; ++i )
    {
        if ( argv[i] == NULL )
        {
            SOLOG( WARN, "Command line option %d is (null)", i );
            continue;
        }

        if ( strncmp( argv[i], "-Wx,", 4 ) == 0 )
        {
            bool ok = true;
            SOLOG( TRACE, "'%s': CrossCC option", argv[i] );

            if ( foreach( argv[i] + 4, ",", parse_option, &ok ) <= 0 || ! ok )
            {
                SOLOG( ERR, "Failed to parse options from '%s'", argv[i] );
                return false;
            }
        }
        else
        {
            string arg;
            init( &arg );
            SOLOG( TRACE, "'%s': Passthrough option", argv[i] );
            push_fmt( &arg, argv[i] );
            push( &g_ctx.passthrough, arg );
        }
    }

    return true;
}

static bool parse_bool( bool * dest, strspan_t span )
{
    size_t len;

    if ( ! dest )
    {
        return true;
    }

    if ( ! span.begin || span.begin >= span.end )
    {
        *dest = true;
        return true;
    }

    len = (size_t)( span.end - span.begin );

    if ( ( len == 4 && strnicmp( span.begin, "true", 4 ) == 0 ) ||
         ( len == 1 && strnicmp( span.begin, "1", 1 ) == 0 ) ||
         ( len == 3 && strnicmp( span.begin, "yes", 3 ) == 0 ) ||
         ( len == 2 && strnicmp( span.begin, "on", 2 ) == 0 ) )
    {
        *dest = true;
    }
    else if ( ( len == 5 && strnicmp( span.begin, "false", 5 ) == 0 ) ||
              ( len == 1 && strnicmp( span.begin, "0", 1 ) == 0 ) ||
              ( len == 2 && strnicmp( span.begin, "no", 2 ) == 0 ) ||
              ( len == 3 && strnicmp( span.begin, "off", 3 ) == 0 ) )
    {
        *dest = false;
    }
    else
    {
        SOLOG( WARN, "Unrecognized boolean value '%.*s', defaulting to true", (int)len, span.begin );
        *dest = true;
    }

    return true;
}

/* While using 'long' as type, the only currently supported option is
 * verbosity, which accepts single-digit values only. Therefore we do
 * not do a proper string-to-long here, but consider anything beyond
 * one digit an error.
 */
static bool parse_long( long * dest, strspan_t span )
{
    char const * p = span.begin;

    if ( ! span.begin || span.begin >= span.end )
    {
        *dest = 2;
        return true;
    }

    *dest = 0;

    while ( p < span.end )
    {
        if ( isdigit( (unsigned char)*p ) )
        {
            *dest = *dest * 10 + ( *p - '0' );
            ++p;
        }
        else
        {
            SOLOG( WARN, "Option value '%.*s' not numerical", (size_t)( span.end - span.begin ), span.begin );
            return true;
        }
    }

    return true;
}

static bool parse_string( string * dest, strspan_t span )
{
    if ( ( dest == &g_ctx.target || dest == &g_ctx.mode ) && size( dest ) > 0 )
    {
        char const * name = ( dest == &g_ctx.target ) ? "target" : "mode";
        size_t len = (size_t)( span.end - span.begin );

        if ( size( dest ) == len && strncmp( first( dest ), span.begin, len ) == 0 )
        {
            SOLOG( WARN, "Option '%s' already set to '%s'", name, first( dest ) );
            return true;
        }

        SOLOG( ERR, "Option '%s' already set to '%s', cannot change to '%.*s'",
               name, first( dest ), (int)len, span.begin );
        return false;
    }

    clear( dest );
    push_n( dest, span.begin, (size_t)( span.end - span.begin ) );
    return true;
}

static bool parse_option( string * option, void * udata )
{
    bool * ok = (bool *)udata;
    strspan_t span;

    if ( option == NULL || size( option ) == 0 || first( option ) == NULL )
    {
        SOLOG( ERR, "Option is NULL / empty" );
        *ok = false;
        return false;
    }

    switch ( *first( option ) )
    {
#define X( name, initial, type, desc ) \
        case initial: \
            if ( strncmp( first( option ), #name, sizeof( #name ) - 1 ) || \
                    ( size( option ) > sizeof( #name ) - 1 && \
                      *( first( option ) + sizeof( #name ) - 1 ) != '=' ) ) \
            { \
                span.begin = first( option ) + 1; \
                if ( size( option ) > 1 && *( first( option ) + 1 ) == '=' ) \
                { \
                    ++span.begin; \
                } \
            } \
            else \
            { \
                span.begin = first( option ) + sizeof( #name ) - 1; \
                if ( span.begin < end( option ) && *span.begin == '=' ) \
                { \
                    ++span.begin; \
                } \
            } \
            span.end = end( option ); \
            if ( ! parse_ ## type( &g_ctx.name, span ) ) \
            { \
                *ok = false; \
                return false; \
            } \
            break;
        OPTIONS( X )
#undef X
        default:
            SOLOG( ERR, "Option '%s' invalid", first( option ) );
            *ok = false;
            return false;
    }

    return true;
}

#include "options.h"

#include "context.h"
#include "utils.h"

#include "support/solog.h"

#include <ctype.h>
#include <string.h>

static void parse_bool( bool * dest, strspan_t span );
static void parse_long( long * dest, strspan_t span );
static void parse_string( string * dest, strspan_t span );

static bool parse_option( string * option, void * unused );

static string exe_basename( char const * path )
{
    string name;

    init( &name );

    if ( path && *path )
    {
        strspan_t span;
        char const * sep;
        char const * base;
        size_t len;

        span.begin = path;
        span.end = path + strlen( path );
        sep = strrpbrk( &span, "/\\" );
        base = sep ? sep + 1 : path;

        if ( *base )
        {
            push_fmt( &name, base );
            len = size( &name );

            /* strip ".exe" case-insensitively (Windows) */
            if ( len > 4 && stricmp( first( &name ) + len - 4, ".exe" ) == 0 )
            {
                erase_n( &name, len - 4, 4 );
            }
        }
    }

    return name;
}

void parse_options( int argc, char * argv[] )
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
            char * hyphen = strrpbrk( &span, "-" );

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
                    exit( EXIT_FAILURE );
                }
            }
        }
    }

    if ( argc <= 1 || argv == NULL )
    {
        SOLOG( ERR, "No command line arguments to parse." );
        return;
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
            SOLOG( TRACE, "'%s': CrossCC option", argv[i] );

            if ( foreach( argv[i] + 4, ",", parse_option, NULL ) <= 0 )
            {
                SOLOG( ERR, "Failed to parse options from '%s'", argv[i] );
                exit( EXIT_FAILURE );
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
}

static void parse_bool( bool * dest, strspan_t span )
{
    size_t len;

    if ( ! dest )
    {
        return;
    }

    if ( ! span.begin || span.begin >= span.end )
    {
        *dest = true;
        return;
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
}

/* While using 'long' as type, the only currently supported option is
 * verbosity, which accepts single-digit values only. Therefore we do
 * not do a proper string-to-long here, but consider anything beyond
 * one digit an error.
 */
static void parse_long( long * dest, strspan_t span )
{
    char const * p = span.begin;

    if ( ! span.begin || span.begin >= span.end )
    {
        *dest = 2;
        return;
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
            return;
        }
    }
}

static void parse_string( string * dest, strspan_t span )
{
    if ( ( dest == &g_ctx.target || dest == &g_ctx.mode ) && size( dest ) > 0 )
    {
        char const * name = ( dest == &g_ctx.target ) ? "target" : "mode";
        size_t len = (size_t)( span.end - span.begin );

        if ( size( dest ) == len && strncmp( first( dest ), span.begin, len ) == 0 )
        {
            SOLOG( WARN, "Option '%s' already set to '%s'", name, first( dest ) );
            return;
        }

        SOLOG( ERR, "Option '%s' already set to '%s', cannot change to '%.*s'",
               name, first( dest ), (int)len, span.begin );
        exit( EXIT_FAILURE );
    }

    clear( dest );
    push_n( dest, span.begin, (size_t)( span.end - span.begin ) );
}

static bool parse_option( string * option, void * unused )
{
    strspan_t span;
    (void)unused;

    if ( option == NULL || size( option ) == 0 || first( option ) == NULL )
    {
        SOLOG( ERR, "Option is NULL / empty" );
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
            parse_ ## type( &g_ctx.name, span ); \
            break;
        OPTIONS( X )
#undef X
        default:
            SOLOG( ERR, "Option '%s' invalid", first( option ) );
            return false;
    }

    return true;
}

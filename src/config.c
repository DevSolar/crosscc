#include "config.h"

#include "context.h"
#include "expand.h"
#include "filesystem.h"
#include "support/cc_include.h"
#include "support/solog.h"
#include "utils.h"

#include <stdlib.h>

/* Location of the user-local config file */
static string local_config_file( void )
{
    char const * conf_env;
    string config_dir;

    init( &config_dir );

#ifdef _WIN32
    conf_env = getenv( "APPDATA" );

    if ( conf_env && *conf_env )
    {
        push_fmt( &config_dir, conf_env );
    }
#else
    conf_env = getenv( "XDG_CONFIG_HOME" );

    if ( conf_env && *conf_env )
    {
        push_fmt( &config_dir, conf_env );
    }
    else
    {
        char const * home = getenv( "HOME" );

        if ( home && *home )
        {
            push_fmt( &config_dir, home, "/.config" );
        }
    }
#endif

    if ( size( &config_dir ) > 0 )
    {
        push_fmt( &config_dir, "/crosscc/config.ini" );
    }

    return config_dir;
}

/* Location of the global (system-wide) config file */
static string global_config_file( void )
{
    string config_file;

    init( &config_file );

#ifdef CROSSCC_DATADIR
    push_fmt( &config_file, CROSSCC_DATADIR "/ini/config.ini" );
#endif

    return config_file;
}

/* Parse [...] */
static bool parse_section( string * line, string * section )
{
    /* End of section name */
    char const * s = strchr( first( line ) + 1, ']' );
    char const * p;

    if ( s == NULL )
    {
        SOLOG( ERR, "Unpaired '['" );
        return false;
    }

    /* Get whatever is after the ']' */
    p = ltrim( s + 1 );

    if ( *p == '\0' || *p == ';' || *p == '#' )
    {
        /* No text, or comment only after the ']' */
        clear( section );
        push_n( section, first( line ) + 1, (size_t)( s - first( line ) - 1 ) );
        ltrim_str( section );
        rtrim_str( section );
        SOLOG( TRACE, "Section '%s'", first( section ) );
    }
    else
    {
        SOLOG( ERR, "Excess text after section declaration" );
        return false;
    }

    return true;
}

/* Parse x = y */
static bool parse_key_value( string * line, string * section, map( string, string ) * settings )
{
    /* Pointing at the assignment */
    char const * s = strpbrk( first( line ), ":=" );
    char const * val;
    string raw_key;
    string key;
    string value;

    if ( s == NULL )
    {
        SOLOG( ERR, "'%s': No assignment", first( line ) );
        return false;
    }

    if ( s == first( line ) )
    {
        SOLOG( ERR, "'%s': Empty key", first( line ) );
        return false;
    }

    /* Extract and trim key */
    init( &raw_key );
    push_n( &raw_key, first( line ), (size_t)( s - first( line ) ) );
    rtrim_str( &raw_key );

    if ( size( &raw_key ) == 0 )
    {
        SOLOG( ERR, "'%s': Empty key", first( line ) );
        cleanup( &raw_key );
        return false;
    }

    val = ltrim( s + 1 );
    init( &value );

    if ( *val == '"' || *val == '\'' )
    {
        /* Quoted value */
        char const * p = strchr( val + 1, *val );
        char const * tail;

        if ( ! p )
        {
            SOLOG( ERR, "'%s': Unpaired '%c'", val, *val );
            cleanup( &raw_key );
            cleanup( &value );
            return false;
        }

        /* Getting the quoted value (no quote escaping) */
        push_n( &value, val + 1, (size_t)( p - ( val + 1 ) ) );
        tail = ltrim( p + 1 );

        if ( *tail && *tail != ';' && *tail != '#' )
        {
            SOLOG( ERR, "'%s': Excess text after quoted value", first( &value ) );
            cleanup( &raw_key );
            cleanup( &value );
            return false;
        }
    }
    else
    {
        char const * p = val;

        while ( *p )
        {
            if ( *p == '#' || ( *p == ';' && ( p == val || *( p - 1 ) == ' ' || *( p - 1 ) == '\t' ) ) )
            {
                break;
            }

            ++p;
        }

        push_n( &value, val, (size_t)( p - val ) );
        rtrim_str( &value );
    }

    init( &key );

    if ( size( section ) > 0 )
    {
        push_fmt( &key, first( section ), "." );
    }

    push_fmt( &key, first( &raw_key ) );
    clear( line );
    push_fmt( line, first( &raw_key ) );
    cleanup( &raw_key );

    SOLOG( TRACE, "Insert {%s}, {%s}", first( &key ), first( &value ) );

    if ( insert( settings, key, value ) == NULL )
    {
        cleanup( &key );
        cleanup( &value );
        return false;
    }

    return true;
}

#define MAX_INCLUDE_DEPTH 8

static bool parse_into( char const * filename, map( string, string ) * settings, int depth );

static void build_ini_path( string * out, string const * dir, char const * subdir, char const * name )
{
    clear( out );

    if ( dir && size( dir ) > 0 )
    {
        push_fmt( out, *dir );
    }

    path_join( out, subdir );
    path_join( out, name );

    if ( ! str_ends_with( out, ".ini" ) )
    {
        push_fmt( out, ".ini" );
    }
}

typedef struct
{
    char const * name;
    string * found_path;
} include_search_t;

static bool find_include_cb( string * dir, void * udata )
{
    include_search_t * ctx = (include_search_t *)udata;
    string path;

    init( &path );
    build_ini_path( &path, dir, "inc", ctx->name );

    if ( file_readable( first( &path ) ) )
    {
        push_fmt( ctx->found_path, path );
    }

    cleanup( &path );
    return size( ctx->found_path ) == 0;
}

typedef struct
{
    map( string, string ) * settings;
    string const * inifiles;
    int depth;
    int ok;
} include_list_t;

static bool parse_include_cb( string * token, void * udata )
{
    include_list_t * ctx = (include_list_t *)udata;
    string inc_path;
    include_search_t search;

    ltrim_str( token );
    rtrim_str( token );

    if ( size( token ) == 0 )
    {
        return true;
    }

    init( &inc_path );
    search.name = first( token );
    search.found_path = &inc_path;

    foreach( first( ctx->inifiles ), ";", find_include_cb, &search );

    if ( size( &inc_path ) == 0 )
    {
        SOLOG( ERR, "'inc/%s.ini' not found in any of '%s'.", first( token ), first( ctx->inifiles ) );
        cleanup( &inc_path );
        ctx->ok = 0;
        return false;
    }

    if ( ! parse_into( first( &inc_path ), ctx->settings, ctx->depth + 1 ) )
    {
        cleanup( &inc_path );
        ctx->ok = 0;
        return false;
    }

    cleanup( &inc_path );
    return true;
}

static bool process_includes( map( string, string ) * settings, int depth )
{
    string * raw_inc = get( settings, "settings.include" );
    string inifiles;
    string inc_list;
    include_list_t ctx;

    if ( ! raw_inc || size( raw_inc ) == 0 )
    {
        return true;
    }

    init_clone( &inc_list, raw_inc );
    expand( &inc_list, NULL );
    inifiles = get_setting_expanded( "settings", "inifiles" );

    ctx.settings = settings;
    ctx.inifiles = &inifiles;
    ctx.depth = depth;
    ctx.ok = 1;

    if ( foreach( first( &inc_list ), ";", parse_include_cb, &ctx ) < 0 )
    {
        ctx.ok = 0;
    }

    cleanup( &inifiles );
    cleanup( &inc_list );
    return ctx.ok != 0;
}

/* Parse .ini file into target settings map */
static bool parse_into( char const * filename, map( string, string ) * settings, int depth )
{
    FILE * fh;
    int lineno = 0;
    int rc;
    string section;
    string line;
    bool ok = true;

    if ( depth > MAX_INCLUDE_DEPTH )
    {
        SOLOG( ERR, "Maximum include depth (%d) exceeded at '%s'.", MAX_INCLUDE_DEPTH, filename ? filename : "(null)" );
        return false;
    }

    init( &section );
    init( &line );

    if ( ! filename || ! *filename || ( fh = fopen( filename, "r" ) ) == NULL )
    {
        SOLOG( ERR, "Could not read config file." );
        cleanup( &section );
        cleanup( &line );
        return false;
    }

    while ( ( rc = get_line( fh, &line, &lineno ) ) > 0 )
    {
        switch ( *first( &line ) )
        {
            case '#':
            case ';':
            case '\0':
                continue;
            case '[':
                if ( ! parse_section( &line, &section ) )
                {
                    SOLOG( ERR, "Malformed .ini file: '%s', line %d", filename, lineno );
                    ok = false;
                    goto end;
                }
                break;
            default:
                if ( ! parse_key_value( &line, &section, settings ) )
                {
                    SOLOG( ERR, "Malformed .ini file: '%s', line %d", filename, lineno );
                    ok = false;
                    goto end;
                }

                if ( str_eq( &section, "settings" ) && str_eq( &line, "include" ) )
                {
                    if ( ! process_includes( settings, depth ) )
                    {
                        ok = false;
                        goto end;
                    }
                }
                break;
        }
    }

    if ( rc < 0 )
    {
        ok = false;
    }

end:
    fclose( fh );
    cleanup( &section );
    cleanup( &line );
    return ok;
}

/* Parse .ini file into the given settings map */
bool parse_ini_file( char const * filename, map( string, string ) * settings )
{
    return parse_into( filename, settings, 0 );
}

/* Parse .ini file into global context settings */
static bool parse( char const * filename )
{
    return parse_ini_file( filename, &g_ctx.settings );
}

/* Determine main .ini file, parse */
bool load_ini( void )
{
    string ini_file;
    bool ok;

    if ( size( &g_ctx.config ) > 0 )
    {
        init_clone( &ini_file, &g_ctx.config );
    }
    else if ( file_readable( "crosscc.ini" ) )
    {
        init( &ini_file );
        push_fmt( &ini_file, "crosscc.ini" );
    }
    else
    {
        ini_file = local_config_file();

        if ( size( &ini_file ) == 0 )
        {
            cleanup( &ini_file );
            ini_file = global_config_file();
        }
        else if ( ! file_readable( first( &ini_file ) ) )
        {
            string global = global_config_file();

            if ( size( &global ) > 0 && file_readable( first( &global ) ) )
            {
                cleanup( &ini_file );
                ini_file = global;
            }
            else
            {
                cleanup( &global );
            }
        }
    }

    if ( ! file_readable( first( &ini_file ) ) )
    {
        SOLOG( ERR, "Configuration file '%s' not found.", first( &ini_file ) );
        cleanup( &ini_file );
        return false;
    }

    SOLOG( INFO, "Using main configuration file '%s'.", first( &ini_file ) );
    ok = parse( first( &ini_file ) );
    cleanup( &ini_file );
    return ok;
}

bool resolve_mode( void )
{
    string * mapped;

    if ( size( &g_ctx.mode ) == 0 )
    {
        SOLOG( ERR, "No mode specified." );
        return false;
    }

    mapped = get_setting( "modes", first( &g_ctx.mode ) );

    if ( mapped == NULL || size( mapped ) == 0 )
    {
        SOLOG( ERR, "Invalid mode '%s'.", first( &g_ctx.mode ) );
        return false;
    }

    clear( &g_ctx.mode );
    push_fmt( &g_ctx.mode, *mapped );
    SOLOG( TRACE, "Mapped mode to '%s'", first( &g_ctx.mode ) );
    return true;
}

/* Parse target .ini file */
static bool load_target_ini_cb( string * dir, void * udata )
{
    string * ini_file = (string *)udata;
    string path;
    init( &path );

    build_ini_path( &path, dir, NULL, first( &g_ctx.target ) );

    if ( file_readable( first( &path ) ) )
    {
        push_fmt( ini_file, path );
    }

    cleanup( &path );
    return size( ini_file ) == 0;
}

bool load_target_ini( void )
{
    string inifiles;
    string ini_file;
    bool ok = false;

    if ( size( &g_ctx.target ) > 0 )
    {
        init( &ini_file );

        inifiles = get_setting_expanded( "settings", "inifiles" );
        foreach( first( &inifiles ), ";", load_target_ini_cb, &ini_file );

        if ( size( &ini_file ) > 0 )
        {
            ok = parse( first( &ini_file ) );
        }
        else
        {
            SOLOG( ERR, "'%s.ini' not found in any of '%s'.", first( &g_ctx.target ), first( &inifiles ) );
        }

        cleanup( &ini_file );
        cleanup( &inifiles );
        return ok;
    }
    else
    {
        SOLOG( ERR, "No target specified." );
        return false;
    }
}

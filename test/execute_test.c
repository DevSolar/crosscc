#define _POSIX_C_SOURCE 200809L
#include "support/greatest.h"
#include "support/solog.h"
#include "execute.h"
#include "context.h"

#include <stdio.h>
#include <string.h>

static void push_str( vec( string ) * list, char const * s )
{
    string item;
    init( &item );
    push_fmt( &item, s );
    push( list, item );
}

TEST test_execute_exit_codes( void )
{
    cmdline_t cmd;

    ctx_init();
    cmdline_init( &cmd );

    push_str( &cmd.args, "sh" );
    push_str( &cmd.args, "-c" );
    push_str( &cmd.args, "exit 0" );
    ASSERT_EQ( 0, execute_cmdline( &cmd ) );
    cmdline_cleanup( &cmd );

    cmdline_init( &cmd );
    push_str( &cmd.args, "sh" );
    push_str( &cmd.args, "-c" );
    push_str( &cmd.args, "exit 42" );
    ASSERT_EQ( 42, execute_cmdline( &cmd ) );
    cmdline_cleanup( &cmd );

    ctx_cleanup();
    PASS();
}

TEST test_execute_env_vars( void )
{
    cmdline_t cmd;

    ctx_init();
    cmdline_init( &cmd );

    push_str( &cmd.env, "CROSSCC_TEST_VAR=hello_world" );
    push_str( &cmd.args, "sh" );
    push_str( &cmd.args, "-c" );
    push_str( &cmd.args, "test \"$CROSSCC_TEST_VAR\" = hello_world" );

    ASSERT_EQ( 0, execute_cmdline( &cmd ) );

    cmdline_cleanup( &cmd );
    ctx_cleanup();
    PASS();
}

TEST test_execute_dryrun( void )
{
    cmdline_t cmd;
    FILE * cap_fh;
    FILE * saved_stream = solog_config.stream;
    solog_level_t saved_level = solog_config.level;
    char buf[ 512 ];
    size_t nread;

    ctx_init();
    g_ctx.dryrun = true;
    cmdline_init( &cmd );

    push_str( &cmd.env, "FOO=bar" );
    push_str( &cmd.env, "MSG=hello world" );
    push_str( &cmd.args, "nonexistent-command-should-not-run-99999" );
    push_str( &cmd.args, "arg with space" );

    cap_fh = tmpfile();
    ASSERT( cap_fh != NULL );
    solog_config.stream = cap_fh;
    solog_config.level = SOLOG_LVL_INFO;

    ASSERT_EQ( 0, execute_cmdline( &cmd ) );

    solog_config.stream = saved_stream;
    solog_config.level = saved_level;

    rewind( cap_fh );
    nread = fread( buf, 1, sizeof( buf ) - 1, cap_fh );
    buf[ nread ] = '\0';
    fclose( cap_fh );

    cmdline_cleanup( &cmd );
    ctx_cleanup();

    ASSERT( strstr( buf, "[dryrun] FOO=bar MSG=\"hello world\" nonexistent-command-should-not-run-99999 \"arg with space\"" ) != NULL );

    PASS();
}

TEST test_execute_bg_and_dryrun( void )
{
    cmdline_t cmd;
    FILE * cap_fh;
    FILE * saved_stream = solog_config.stream;
    solog_level_t saved_level = solog_config.level;
    char buf[ 512 ];
    size_t nread;

    /* Dryrun prints background command with '&' then foreground command */
    ctx_init();
    g_ctx.dryrun = true;
    cmdline_init( &cmd );

    push_str( &cmd.bg_env, "BG=1" );
    push_str( &cmd.bg_args, "qemu-aarch64" );
    push_str( &cmd.bg_args, "-g" );
    push_str( &cmd.bg_args, "1234" );
    push_str( &cmd.args, "gdb-multiarch" );
    push_str( &cmd.args, "my_app" );

    cap_fh = tmpfile();
    ASSERT( cap_fh != NULL );
    solog_config.stream = cap_fh;
    solog_config.level = SOLOG_LVL_INFO;

    ASSERT_EQ( 0, execute_cmdline( &cmd ) );

    solog_config.stream = saved_stream;
    solog_config.level = saved_level;

    rewind( cap_fh );
    nread = fread( buf, 1, sizeof( buf ) - 1, cap_fh );
    buf[ nread ] = '\0';
    fclose( cap_fh );

    cmdline_cleanup( &cmd );
    ctx_cleanup();

    ASSERT( strstr( buf, "[dryrun] BG=1 qemu-aarch64 -g 1234 &" ) != NULL );
    ASSERT( strstr( buf, "[dryrun] gdb-multiarch my_app" ) != NULL );

    /* Real execution spawns bg_args, waits for args, and terminates bg_args */
    ctx_init();
    cmdline_init( &cmd );

    push_str( &cmd.bg_args, "sh" );
    push_str( &cmd.bg_args, "-c" );
    push_str( &cmd.bg_args, "sleep 10" );
    push_str( &cmd.args, "sh" );
    push_str( &cmd.args, "-c" );
    push_str( &cmd.args, "exit 7" );

    ASSERT_EQ( 7, execute_cmdline( &cmd ) );

    cmdline_cleanup( &cmd );
    ctx_cleanup();
    PASS();
}

TEST test_execute_errors( void )
{
    cmdline_t cmd;

    ctx_init();
    cmdline_init( &cmd );

    /* NULL or empty command line */
    ASSERT_EQ( EXIT_FAILURE, execute_cmdline( NULL ) );
    ASSERT_EQ( EXIT_FAILURE, execute_cmdline( &cmd ) );

    /* Missing executable returns 127 on POSIX */
    push_str( &cmd.args, "nonexistent-binary-crosscc-test-99999" );
    ASSERT_EQ( 127, execute_cmdline( &cmd ) );

    cmdline_cleanup( &cmd );
    ctx_cleanup();
    PASS();
}

SUITE( execute_suite )
{
    RUN_TEST( test_execute_exit_codes );
    RUN_TEST( test_execute_env_vars );
    RUN_TEST( test_execute_dryrun );
    RUN_TEST( test_execute_bg_and_dryrun );
    RUN_TEST( test_execute_errors );
}

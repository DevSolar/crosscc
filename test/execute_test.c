#define _POSIX_C_SOURCE 200809L
#include "support/greatest.h"
#include "execute.h"
#include "context.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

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
    char const * out_file = "test_execute_dryrun_out_tmp.txt";
    cmdline_t cmd;
    int saved_stdout;
    FILE * cap_fh;
    char buf[ 256 ];
    size_t nread;

    ctx_init();
    g_ctx.dryrun = true;
    cmdline_init( &cmd );

    push_str( &cmd.env, "FOO=bar" );
    push_str( &cmd.args, "nonexistent-command-should-not-run-99999" );
    push_str( &cmd.args, "arg with space" );

    fflush( stdout );
    saved_stdout = dup( STDOUT_FILENO );
    ASSERT( saved_stdout >= 0 );
    cap_fh = fopen( out_file, "w" );
    ASSERT( cap_fh != NULL );
    dup2( fileno( cap_fh ), STDOUT_FILENO );
    fclose( cap_fh );

    ASSERT_EQ( 0, execute_cmdline( &cmd ) );

    fflush( stdout );
    dup2( saved_stdout, STDOUT_FILENO );
    close( saved_stdout );

    cap_fh = fopen( out_file, "r" );
    ASSERT( cap_fh != NULL );
    nread = fread( buf, 1, sizeof( buf ) - 1, cap_fh );
    buf[ nread ] = '\0';
    fclose( cap_fh );
    remove( out_file );

    ASSERT_STR_EQ( "[dryrun] FOO=bar nonexistent-command-should-not-run-99999 \"arg with space\"\n", buf );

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
    RUN_TEST( test_execute_errors );
}

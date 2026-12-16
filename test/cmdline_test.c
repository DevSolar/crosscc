#define _POSIX_C_SOURCE 200809L
#include "support/greatest.h"
#include "cmdline.h"
#include "config.h"
#include "context.h"

#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void set_setting( char const * key, char const * val )
{
    string k, v;
    init( &k );
    init( &v );
    push_fmt( &k, key );
    push_fmt( &v, val );
    insert( &g_ctx.settings, k, v );
}

static char const * arg_at( cmdline_t * cmd, size_t idx )
{
    string * s = get( &cmd->args, idx );
    return first( s );
}

static char const * bg_arg_at( cmdline_t * cmd, size_t idx )
{
    string * s = get( &cmd->bg_args, idx );
    return first( s );
}

static char const * bg_env_at( cmdline_t * cmd, size_t idx )
{
    string * s = get( &cmd->bg_env, idx );
    return first( s );
}

static char const * env_at( cmdline_t * cmd, size_t idx )
{
    string * s = get( &cmd->env, idx );
    return first( s );
}

static void push_passthrough( char const * arg )
{
    string s;
    init( &s );
    push_fmt( &s, arg );
    push( &g_ctx.passthrough, s );
}

TEST test_cmdline_compiler_c( void )
{
    cmdline_t cmd;

    ctx_init();
    cmdline_init( &cmd );

    push_fmt( &g_ctx.mode, "compiler-c" );
    push_fmt( &g_ctx.build, "debug" );
    push_fmt( &g_ctx.optimize, "speed" );
    g_ctx.sanitize = true;
    g_ctx.profile = true;

    set_setting( "supermodes.compiler-c", "compiler" );
    set_setting( "sysroot.link", "static" );
    set_setting( "sysroot.env", "SYS_VAR=1" );

    set_setting( "compiler.flags", "-Wall -Wextra" );
    set_setting( "compiler.debug", "-O0 -g" );
    set_setting( "compiler.speed", "-O3" );
    set_setting( "compiler.sanitize", "-fsanitize=address" );
    set_setting( "compiler.profile", "-pg" );
    set_setting( "compiler.static", "-static" );
    set_setting( "compiler.post_flags", "-Wl,--as-needed" );
    set_setting( "compiler.env", "CC_SUPER=yes" );

    set_setting( "compiler-c.binary", "nonexistent-cross-gcc-12345" );
    set_setting( "compiler-c.flags", "-std=c11" );
    set_setting( "compiler-c.post_flags", "-lm" );
    set_setting( "compiler-c.env", "CC_MODE=c" );

    push_passthrough( "main.c" );
    push_passthrough( "-o" );
    push_passthrough( "main" );

    build_cmdline( &cmd );

    ASSERT_EQ( 15, size( &cmd.args ) );
    ASSERT_STR_EQ( "nonexistent-cross-gcc-12345", arg_at( &cmd, 0 ) );
    ASSERT_STR_EQ( "-Wall", arg_at( &cmd, 1 ) );
    ASSERT_STR_EQ( "-Wextra", arg_at( &cmd, 2 ) );
    ASSERT_STR_EQ( "-std=c11", arg_at( &cmd, 3 ) );
    ASSERT_STR_EQ( "-O0", arg_at( &cmd, 4 ) );
    ASSERT_STR_EQ( "-g", arg_at( &cmd, 5 ) );
    ASSERT_STR_EQ( "-O3", arg_at( &cmd, 6 ) );
    ASSERT_STR_EQ( "-fsanitize=address", arg_at( &cmd, 7 ) );
    ASSERT_STR_EQ( "-pg", arg_at( &cmd, 8 ) );
    ASSERT_STR_EQ( "-static", arg_at( &cmd, 9 ) );
    ASSERT_STR_EQ( "main.c", arg_at( &cmd, 10 ) );
    ASSERT_STR_EQ( "-o", arg_at( &cmd, 11 ) );
    ASSERT_STR_EQ( "main", arg_at( &cmd, 12 ) );
    ASSERT_STR_EQ( "-Wl,--as-needed", arg_at( &cmd, 13 ) );
    ASSERT_STR_EQ( "-lm", arg_at( &cmd, 14 ) );

    ASSERT_EQ( 3, size( &cmd.env ) );
    ASSERT_STR_EQ( "SYS_VAR=1", env_at( &cmd, 0 ) );
    ASSERT_STR_EQ( "CC_SUPER=yes", env_at( &cmd, 1 ) );
    ASSERT_STR_EQ( "CC_MODE=c", env_at( &cmd, 2 ) );

    cmdline_cleanup( &cmd );
    ctx_cleanup();
    PASS();
}

TEST test_cmdline_binary_resolution( void )
{
    cmdline_t cmd;
    char const * bin;

    ctx_init();
    cmdline_init( &cmd );

    push_fmt( &g_ctx.mode, "compiler-c" );
    set_setting( "compiler-c.binary", "nonexistent-tool-xyz;sh" );

    build_cmdline( &cmd );

    ASSERT( size( &cmd.args ) >= 1 );
    bin = arg_at( &cmd, 0 );
    ASSERT( strstr( bin, "sh" ) != NULL );
    ASSERT( strcmp( bin, "nonexistent-tool-xyz" ) != 0 );

    cmdline_cleanup( &cmd );
    ctx_cleanup();
    PASS();
}

TEST test_cmdline_runner_prepended( void )
{
    cmdline_t cmd;

    ctx_init();
    cmdline_init( &cmd );

    push_fmt( &g_ctx.mode, "debugger" );
    set_setting( "runner.binary", "mock-qemu-aarch64" );
    set_setting( "runner.flags", "-cpu max" );
    set_setting( "runner.env", "QEMU_LD_PREFIX=/sysroot" );
    set_setting( "debugger.runner", "true" );
    set_setting( "debugger.binary", "mock-gdb-multiarch" );
    set_setting( "debugger.flags", "-q" );
    push_passthrough( "a.out" );

    build_cmdline( &cmd );

    ASSERT_EQ( 6, size( &cmd.args ) );
    ASSERT_STR_EQ( "mock-qemu-aarch64", arg_at( &cmd, 0 ) );
    ASSERT_STR_EQ( "-cpu", arg_at( &cmd, 1 ) );
    ASSERT_STR_EQ( "max", arg_at( &cmd, 2 ) );
    ASSERT_STR_EQ( "mock-gdb-multiarch", arg_at( &cmd, 3 ) );
    ASSERT_STR_EQ( "-q", arg_at( &cmd, 4 ) );
    ASSERT_STR_EQ( "a.out", arg_at( &cmd, 5 ) );
    ASSERT_EQ( 1, size( &cmd.env ) );
    ASSERT_STR_EQ( "QEMU_LD_PREFIX=/sysroot", env_at( &cmd, 0 ) );

    cmdline_cleanup( &cmd );
    ctx_cleanup();
    PASS();
}

TEST test_cmdline_runner_mode( void )
{
    cmdline_t cmd;

    ctx_init();
    cmdline_init( &cmd );

    push_fmt( &g_ctx.mode, "runner" );
    push_fmt( &g_ctx.build, "debug" );
    set_setting( "runner.binary", "mock-qemu-aarch64" );
    set_setting( "runner.flags", "-cpu max" );
    set_setting( "runner.debug", "-g 1234" );
    push_passthrough( "my_app" );

    build_cmdline( &cmd );

    /* [runner].debug is reserved for mode=debugger, not mode=runner */
    ASSERT_EQ( 4, size( &cmd.args ) );
    ASSERT_STR_EQ( "mock-qemu-aarch64", arg_at( &cmd, 0 ) );
    ASSERT_STR_EQ( "-cpu", arg_at( &cmd, 1 ) );
    ASSERT_STR_EQ( "max", arg_at( &cmd, 2 ) );
    ASSERT_STR_EQ( "my_app", arg_at( &cmd, 3 ) );
    ASSERT_EQ( 0, size( &cmd.bg_args ) );

    cmdline_cleanup( &cmd );
    ctx_cleanup();
    PASS();
}

TEST test_cmdline_debugger_with_runner_debug( void )
{
    cmdline_t cmd;

    /* With [runner].debug set, mode=debugger populates bg_args/bg_env */
    ctx_init();
    cmdline_init( &cmd );

    push_fmt( &g_ctx.mode, "debugger" );
    set_setting( "sysroot.env", "SYS_VAR=1" );
    set_setting( "runner.binary", "mock-qemu-aarch64" );
    set_setting( "runner.flags", "-cpu max" );
    set_setting( "runner.debug", "-g 1234" );
    set_setting( "runner.env", "QEMU_LD_PREFIX=/sysroot" );
    set_setting( "debugger.binary", "mock-gdb-multiarch" );
    set_setting( "debugger.flags", "-ex \"target remote :1234\"" );
    set_setting( "debugger.env", "GDB_VAR=2" );
    push_passthrough( "my_app" );

    build_cmdline( &cmd );

    ASSERT_EQ( 4, size( &cmd.args ) );
    ASSERT_STR_EQ( "mock-gdb-multiarch", arg_at( &cmd, 0 ) );
    ASSERT_STR_EQ( "-ex", arg_at( &cmd, 1 ) );
    ASSERT_STR_EQ( "target remote :1234", arg_at( &cmd, 2 ) );
    ASSERT_STR_EQ( "my_app", arg_at( &cmd, 3 ) );
    ASSERT_EQ( 2, size( &cmd.env ) );
    ASSERT_STR_EQ( "SYS_VAR=1", env_at( &cmd, 0 ) );
    ASSERT_STR_EQ( "GDB_VAR=2", env_at( &cmd, 1 ) );

    ASSERT_EQ( 6, size( &cmd.bg_args ) );
    ASSERT_STR_EQ( "mock-qemu-aarch64", bg_arg_at( &cmd, 0 ) );
    ASSERT_STR_EQ( "-cpu", bg_arg_at( &cmd, 1 ) );
    ASSERT_STR_EQ( "max", bg_arg_at( &cmd, 2 ) );
    ASSERT_STR_EQ( "-g", bg_arg_at( &cmd, 3 ) );
    ASSERT_STR_EQ( "1234", bg_arg_at( &cmd, 4 ) );
    ASSERT_STR_EQ( "my_app", bg_arg_at( &cmd, 5 ) );
    ASSERT_EQ( 2, size( &cmd.bg_env ) );
    ASSERT_STR_EQ( "SYS_VAR=1", bg_env_at( &cmd, 0 ) );
    ASSERT_STR_EQ( "QEMU_LD_PREFIX=/sysroot", bg_env_at( &cmd, 1 ) );

    cmdline_cleanup( &cmd );
    ctx_cleanup();

    /* Without [runner].debug, mode=debugger does not populate bg_args */
    ctx_init();
    cmdline_init( &cmd );

    push_fmt( &g_ctx.mode, "debugger" );
    set_setting( "runner.binary", "mock-qemu-aarch64" );
    set_setting( "debugger.binary", "mock-gdb-multiarch" );
    push_passthrough( "my_app" );

    build_cmdline( &cmd );

    ASSERT_EQ( 2, size( &cmd.args ) );
    ASSERT_EQ( 0, size( &cmd.bg_args ) );

    cmdline_cleanup( &cmd );
    ctx_cleanup();
    PASS();
}

TEST test_cmdline_link_override( void )
{
    cmdline_t cmd;

    ctx_init();
    cmdline_init( &cmd );

    push_fmt( &g_ctx.mode, "compiler-c" );
    push_fmt( &g_ctx.link, "shared" );
    set_setting( "supermodes.compiler-c", "compiler" );
    set_setting( "sysroot.link", "static" );
    set_setting( "compiler.static", "-static" );
    set_setting( "compiler.shared", "-fPIC" );
    set_setting( "compiler-c.binary", "my-gcc" );

    build_cmdline( &cmd );

    ASSERT_EQ( 2, size( &cmd.args ) );
    ASSERT_STR_EQ( "my-gcc", arg_at( &cmd, 0 ) );
    ASSERT_STR_EQ( "-fPIC", arg_at( &cmd, 1 ) );

    cmdline_cleanup( &cmd );
    ctx_cleanup();
    PASS();
}

static int run_build_cmdline_expect_exit( void )
{
    pid_t pid = fork();

    if ( pid == 0 )
    {
        cmdline_t cmd;
        cmdline_init( &cmd );
        build_cmdline( &cmd );
        cmdline_cleanup( &cmd );
        _exit( 0 );
    }

    if ( pid > 0 )
    {
        int status = 0;

        if ( waitpid( pid, &status, 0 ) == pid && WIFEXITED( status ) )
        {
            return WEXITSTATUS( status );
        }
    }

    return -1;
}

TEST test_cmdline_invalid_options_and_default_opt( void )
{
    cmdline_t cmd;

    /* optimize=default succeeds without injecting extra flags */
    ctx_init();
    cmdline_init( &cmd );
    push_fmt( &g_ctx.mode, "compiler-c" );
    push_fmt( &g_ctx.optimize, "default" );
    set_setting( "compiler-c.binary", "my-gcc" );
    build_cmdline( &cmd );
    ASSERT_EQ( 1, size( &cmd.args ) );
    ASSERT_STR_EQ( "my-gcc", arg_at( &cmd, 0 ) );
    cmdline_cleanup( &cmd );
    ctx_cleanup();

    /* Invalid build value exits with EXIT_FAILURE */
    ctx_init();
    push_fmt( &g_ctx.mode, "compiler-c" );
    push_fmt( &g_ctx.build, "binary" );
    set_setting( "compiler-c.binary", "my-gcc" );
    ASSERT_EQ( EXIT_FAILURE, run_build_cmdline_expect_exit() );
    ctx_cleanup();

    /* Invalid optimize value exits with EXIT_FAILURE */
    ctx_init();
    push_fmt( &g_ctx.mode, "compiler-c" );
    push_fmt( &g_ctx.optimize, "flags" );
    set_setting( "compiler-c.binary", "my-gcc" );
    ASSERT_EQ( EXIT_FAILURE, run_build_cmdline_expect_exit() );
    ctx_cleanup();

    /* Invalid link value exits with EXIT_FAILURE */
    ctx_init();
    push_fmt( &g_ctx.mode, "compiler-c" );
    push_fmt( &g_ctx.link, "bogus" );
    set_setting( "compiler-c.binary", "my-gcc" );
    ASSERT_EQ( EXIT_FAILURE, run_build_cmdline_expect_exit() );
    ctx_cleanup();

    PASS();
}

TEST test_cmdline_repo_aarch64_ini( void )
{
    cmdline_t cmd;

    SKIPm( "repo .ini files under development" );

    ctx_init();
    cmdline_init( &cmd );

    push_fmt( &g_ctx.config, "ini/config.ini" );
    push_fmt( &g_ctx.mode, "cc" );
    push_fmt( &g_ctx.target, "aarch64" );
    push_fmt( &g_ctx.build, "release" );

    load_ini();
    resolve_mode();
    set_setting( "settings.inifiles", "ini" );
    load_target_ini();
    set_setting( "sysroot.base", "/opt/sysroots" );
    push_passthrough( "hello.c" );

    build_cmdline( &cmd );

    /* Verify semicolon-separated binary list resolved to an available compiler or fallback */
    ASSERT( size( &cmd.args ) >= 12 );
    ASSERT_STR_EQ( "-Wall", arg_at( &cmd, 1 ) );
    ASSERT_STR_EQ( "-Wextra", arg_at( &cmd, 2 ) );
    ASSERT_STR_EQ( "--target=aarch64-linux-musl", arg_at( &cmd, 3 ) );
    ASSERT_STR_EQ( "--sysroot=/opt/sysroots/aarch64-linux-musl-cross/aarch64-linux-musl", arg_at( &cmd, 4 ) );
    ASSERT_STR_EQ( "-Wno-unused-command-line-argument", arg_at( &cmd, 7 ) );
    ASSERT_STR_EQ( "-O2", arg_at( &cmd, 8 ) );
    ASSERT_STR_EQ( "-DNDEBUG", arg_at( &cmd, 9 ) );
    ASSERT_STR_EQ( "-static", arg_at( &cmd, 10 ) );
    ASSERT_STR_EQ( "hello.c", arg_at( &cmd, 11 ) );

    cmdline_cleanup( &cmd );
    ctx_cleanup();
    PASS();
}

SUITE( cmdline_suite )
{
    RUN_TEST( test_cmdline_compiler_c );
    RUN_TEST( test_cmdline_binary_resolution );
    RUN_TEST( test_cmdline_runner_prepended );
    RUN_TEST( test_cmdline_runner_mode );
    RUN_TEST( test_cmdline_debugger_with_runner_debug );
    RUN_TEST( test_cmdline_link_override );
    RUN_TEST( test_cmdline_invalid_options_and_default_opt );
    RUN_TEST( test_cmdline_repo_aarch64_ini );
}

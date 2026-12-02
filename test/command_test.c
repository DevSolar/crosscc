#include "support/greatest.h"
#include "command.h"

TEST test_dummy( void )
{
    PASS();
}

SUITE( command_suite )
{
    RUN_TEST( test_dummy );
}

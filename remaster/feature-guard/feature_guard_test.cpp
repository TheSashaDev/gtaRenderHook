#include "FeatureGuard.h"

#include <cassert>
#include <stdexcept>
#include <string>

namespace
{
struct MockPass
{
    explicit MockPass( bool good ) : valid( good ) {}
    bool valid;
};
}

int main()
{
    std::string log;
    rh::rw::engine::FeatureGuard guard( [&log]( const std::string &line ) {
        log += line;
        log += '\n';
    } );

    bool disabled = false;
    MockPass *ok = guard.Create<MockPass>(
        "ok", "ok.comp", [] { return new MockPass( true ); },
        []( const MockPass *pass ) { return pass->valid; },
        [&disabled] { disabled = true; } );
    assert( ok != nullptr );
    delete ok;

    MockPass *null_pass = guard.Create<MockPass>(
        "null", "null.comp", [] { return static_cast<MockPass *>( nullptr ); },
        []( const MockPass *pass ) { return pass != nullptr && pass->valid; },
        [&disabled] { disabled = true; } );
    assert( null_pass == nullptr );
    assert( disabled );

    bool threw_disabled = false;
    MockPass *thrown = guard.Create<MockPass>(
        "throw", "throw.comp",
        []() -> MockPass * { throw std::runtime_error( "compile failed" ); },
        []( const MockPass *pass ) { return pass != nullptr && pass->valid; },
        [&threw_disabled] { threw_disabled = true; } );
    assert( thrown == nullptr );
    assert( threw_disabled );

    guard.Summary();
    assert( log.find( "compile failed" ) != std::string::npos );
    assert( log.find( "ok=active" ) != std::string::npos );
    assert( log.find( "null=disabled" ) != std::string::npos );
    return 0;
}

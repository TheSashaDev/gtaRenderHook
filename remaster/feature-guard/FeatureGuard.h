#pragma once

#include <cstddef>
#include <exception>
#include <functional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace rh::rw::engine
{

// Pass factories are deliberately kept at the call site.  This makes a pass
// failure local, and lets a caller disable the corresponding config bit while
// retaining the upstream path.
class FeatureGuard final
{
  public:
    using LogFn = std::function<void( const std::string & )>;

    struct Entry
    {
        std::string name;
        std::string shader;
        std::string reason;
        bool        active = false;
    };

    explicit FeatureGuard( LogFn logger = {} )
        : mLogger( std::move( logger ) )
    {
    }

    template <typename Pass, typename Factory, typename Validity,
              typename Disable>
    Pass *Create( const char *feature, const char *shader, Factory &&factory,
                  Validity &&valid, Disable &&disable )
    {
        try
        {
            Pass *pass = factory();
            if ( pass != nullptr && valid( pass ) )
            {
                mEntries.push_back( { feature, shader, {}, true } );
                return pass;
            }

            delete pass;
            Fail( feature, shader, "factory returned an invalid pass",
                  std::forward<Disable>( disable ) );
        }
        catch ( const std::exception &error )
        {
            Fail( feature, shader, error.what(),
                  std::forward<Disable>( disable ) );
        }
        catch ( ... )
        {
            Fail( feature, shader, "unknown exception",
                  std::forward<Disable>( disable ) );
        }
        return nullptr;
    }

    void Summary() const
    {
        std::ostringstream text;
        text << "FeatureGuard startup: ";
        if ( mEntries.empty() )
        {
            text << "no optional features attempted";
            Emit( text.str() );
            return;
        }

        for ( std::size_t i = 0; i < mEntries.size(); ++i )
        {
            if ( i != 0 )
                text << ", ";
            const Entry &entry = mEntries[i];
            text << entry.name << '=' << ( entry.active ? "active" : "disabled" );
            if ( !entry.active && !entry.reason.empty() )
                text << " (" << entry.reason << ')';
        }
        Emit( text.str() );
    }

    const std::vector<Entry> &Entries() const noexcept { return mEntries; }

  private:
    template <typename Disable>
    void Fail( const char *feature, const char *shader, const char *reason,
               Disable &&disable )
    {
        try
        {
            disable();
        }
        catch ( ... )
        {
            // A configuration callback must never make renderer construction
            // escape the plugin boundary.
        }

        Entry entry{ feature, shader, reason, false };
        mEntries.push_back( entry );

        std::ostringstream text;
        text << "FeatureGuard disabled " << feature << " (shader " << shader
             << "): " << reason;
        Emit( text.str() );
    }

    void Emit( const std::string &text ) const noexcept
    {
        if ( !mLogger )
            return;
        try
        {
            mLogger( text );
        }
        catch ( ... )
        {
            // Logging must not turn an optional feature failure into a crash.
        }
    }

    LogFn             mLogger;
    std::vector<Entry> mEntries;
};

} // namespace rh::rw::engine

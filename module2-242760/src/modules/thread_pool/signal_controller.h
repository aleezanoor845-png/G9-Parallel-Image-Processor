#pragma once

namespace g9::threadpool
{

class SignalController
{
public:
    static bool install();

    static bool takeRefreshRequest();

    static bool shutdownRequested();
};

} // namespace g9::threadpool

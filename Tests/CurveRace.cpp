#include "DSP/DualCurve.h"
#include <thread>

bool runCurveRace()
{
    DualCurveModel curves;
    std::atomic<int> ready { 0 };
    bool valid = true;
    auto start = [&]
    {
        ++ready;
        while (ready.load() < 3)
            std::this_thread::yield();
    };
    std::thread audio ([&]
    {
        start();
        for (int i = 0; i < 16000; ++i)
        {
            curves.beginAudioBlock();
            const float startValue = curves.evalStart (0.25f);
            const float stopValue = curves.evalStop (0.25f);
            valid = valid && startValue >= 0.f && startValue <= 1.f
                          && stopValue >= 0.f && stopValue <= 1.f;
        }
    });
    std::thread restore ([&]
    {
        start();
        for (int i = 0; i < 8000; ++i)
        {
            auto stop = CurveShape::defaultStop();
            stop.tension[0] = (i % 51) / 25.f - 1.f;
            curves.setStop (std::move (stop));
        }
    });
    start();
    for (int i = 0; i < 8000; ++i)
    {
        curves.setStart (CurveShape::defaultStart());
        volatile float result = curves.getStop().evaluate (.37f);
        (void) result;
    }
    restore.join();
    audio.join();
    return valid;
}

#if ! defined (TAPESTOP9000_TESTING)
int main()
{
    return runCurveRace() ? 0 : 1;
}
#endif

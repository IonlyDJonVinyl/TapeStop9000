#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <optional>

// Shared by open editors. No networking, file I/O or callbacks in the processor.
class ReleaseCheck final : private juce::Thread
{
public:
    using Version = std::array<int, 3>;
    static constexpr auto repository = "IonlyDJonVinyl/TapeStop9000";

    ReleaseCheck() : Thread ("TapeStop release check") {}

    ~ReleaseCheck() override
    {
        signalThreadShouldExit();
        if (request != nullptr)
            request->cancel();
        waitForThreadToExit (-1);
    }

    static juce::String releasesPage()
    {
        return "https://github.com/" + juce::String (repository) + "/releases/latest";
    }

    static std::optional<Version> parseVersion (juce::String tag)
    {
        if (tag.startsWithIgnoreCase ("v"))
            tag = tag.substring (1);
        const auto parts = juce::StringArray::fromTokens (tag, ".", "");
        if (parts.size() != 3) return {};

        Version numbers {};
        for (int i = 0; i < 3; ++i)
        {
            const auto part = parts[i];
            if (part.isEmpty() || part.length() > 6 || ! part.containsOnly ("0123456789")) return {};
            numbers[(size_t) i] = part.getIntValue();
        }
        return numbers;
    }

    static juce::String newerTag (const juce::String& json, const juce::String& installed)
    {
        const auto result = juce::JSON::parse (json);
        if (! result.isObject() || ! result.hasProperty ("draft") || ! result.hasProperty ("prerelease")
            || (bool) result["draft"] || (bool) result["prerelease"])
            return {};
        const auto tag = result["tag_name"].toString();
        const auto current = parseVersion (installed);
        const auto latest = parseVersion (tag);
        return current && latest && *latest > *current ? tag : juce::String();
    }

    // Only the message thread starts checks and consumes results. New
    // editors in the same host process share the cooldown and notification.
    juce::String poll (const juce::String& installed)
    {
        if (isThreadRunning()) return {};
        const auto now = juce::Time::getMillisecondCounterHiRes();
        if (request != nullptr)
        {
            request.reset();
            if (completed.load (std::memory_order_acquire))
            {
                nextCheck = now + 24.0 * 60 * 60 * 1000;
                if (available.isNotEmpty() && available != announced)
                {
                    announced = available;
                    return available;
                }
            }
        }

        if (now >= nextCheck)
        {
            nextCheck = now + 60.0 * 60 * 1000;
            completed.store (false, std::memory_order_relaxed);
            version = installed;
            const auto endpoint = "https://api.github.com/repos/" + juce::String (repository) + "/releases/latest";
            request = std::make_unique<juce::WebInputStream> (juce::URL (endpoint), false);
            request->withExtraHeaders ("Accept: application/vnd.github+json\r\nUser-Agent: TapeStop9000\r\n")
                    .withConnectionTimeout (3500).withNumRedirectsToFollow (0);
            startThread (Priority::low);
        }
        return {};
    }

private:
    void run() override
    {
       #if JUCE_WINDOWS && TAPESTOP9000_PRIVATE_RELEASES
        // Private builds can read a release visible to the current user.
        // Query only this repository and the three fields used below.
        const auto gh = juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory)
                            .getChildFile ("GitHub CLI/gh.exe");
        if (gh.existsAsFile())
        {
            juce::ChildProcess query;
            const juce::StringArray args { gh.getFullPathName(), "api", "--hostname", "github.com",
                                           "repos/" + juce::String (repository) + "/releases/latest",
                                           "--jq", "{tag_name,draft,prerelease}" };
            if (threadShouldExit() || ! query.start (args, juce::ChildProcess::wantStdOut))
                return;
            const auto deadline = juce::Time::getMillisecondCounterHiRes() + 7000;
            while (query.isRunning())
            {
                if (threadShouldExit() || juce::Time::getMillisecondCounterHiRes() >= deadline)
                {
                    query.kill();
                    return;
                }
                wait (40);
            }
            if (query.getExitCode() == 0)
            {
                available = newerTag (query.readAllProcessOutput(), version);
                completed.store (true, std::memory_order_release);
            }
            return;
        }
       #endif
        if (threadShouldExit() || ! request->connect (nullptr) || request->getStatusCode() != 200)
            return;

        juce::MemoryOutputStream body;
        constexpr int limit = 256 * 1024;
        body.writeFromInputStream (*request, limit);
        if (threadShouldExit() || body.getDataSize() >= limit || body.getDataSize() == 0)
            return;
        available = newerTag (body.toUTF8(), version);
        completed.store (true, std::memory_order_release);
    }

    inline static double nextCheck = 0;
    inline static juce::String announced;
    std::unique_ptr<juce::WebInputStream> request;
    std::atomic<bool> completed { false };
    juce::String available, version;
};

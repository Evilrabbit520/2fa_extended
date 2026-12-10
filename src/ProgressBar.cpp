#include "ProgressBar.h"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <string>
#include <thread>

void showProgressBar(int remaining, int total)
{
    const int barWidth = 50;

    if (total <= 0)
    {
        total = 1;
    }
    if (remaining < 0)
    {
        remaining = 0;
    }
    if (remaining > total)
    {
        remaining = total;
    }

    const double ratio = static_cast<double>(remaining) / total;
    const int filled = static_cast<int>(ratio * barWidth + 0.5);

    std::cout << '[';
    for (int i = 0; i < barWidth; ++i)
    {
        std::cout << (i < filled ? '#' : ' ');
    }
    std::cout << "] " << std::setw(3) << static_cast<int>(ratio * 100.0) << "% left\r";
    std::cout.flush();
}

int showCountdown()
{
    const int totalSeconds = 30;

    // Seconds left in the current 30 second TOTP window.
    using namespace std::chrono;
    const auto now = duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
    const int remaining = totalSeconds - static_cast<int>(now % totalSeconds);

    for (int left = remaining; left >= 0; --left)
    {
        showProgressBar(left, totalSeconds);
        if (left > 0)
        {
            std::this_thread::sleep_for(seconds(1));
        }
    }

    // Clear the bar so the shell prompt starts on a clean line.
    std::cout << std::string(70, ' ') << '\r';
    std::cout.flush();

    return 0;
}

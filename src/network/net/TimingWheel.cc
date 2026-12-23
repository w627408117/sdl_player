#include "network/net/TimingWheel.h"
#include "network/base/NetWork.h"
#include <iostream>

using namespace wyan::event;

TimingWheel::TimingWheel() : wheels_(4)
{
    wheels_[kTimingTypeSecond].resize(60);
    wheels_[kTimingTypeMinute].resize(60);
    wheels_[kTimingTypeHour].resize(60);
    wheels_[kTimingTypeDay].resize(60);
}
TimingWheel::~TimingWheel()
{
}

void TimingWheel::InsertEntry(uint32_t delay, EntryPtr entryPtr)
{
    if (delay <= 0)
    {
        entryPtr.reset();
    }
    else if (delay < kTimingMintue)
    {
        InsertSecondEntry(delay, entryPtr);
    }
    else if (delay < kTimingHour)
    {
        InsertMinuteEntry(delay, entryPtr);
    }
    else if (delay < kTimingDay)
    {
        InsertHourEntry(delay, entryPtr);
    }
    else
    {
        auto day = delay / kTimingDay;
        if (day > 30)
        {
            NETWORK_ERROR << "It is not support > 30 day!!!";
            return;
        }
        InsertDayEntry(delay, entryPtr);
    }
}
void TimingWheel::OnTimer(int64_t now)
{
    if (last_ts_ == 0)
    {
        last_ts_ = now;
    }

    if (now - last_ts_ < 1000)
    {
        return;
    }

    last_ts_ = now;
    ++tick_;
    Popup(wheels_[kTimingTypeSecond]);
    if (tick_ % kTimingMintue == 0)
    {
        Popup(wheels_[kTimingTypeMinute]);
    }
    else if (tick_ % kTimingHour == 0)
    {
        Popup(wheels_[kTimingTypeHour]);
    }
    else if (tick_ % kTimingDay == 0)
    {
        Popup(wheels_[kTimingTypeDay]);
    }
}
void TimingWheel::Popup(Wheel &bq)
{
    WheelEntry tmp;
    bq.front().swap(tmp);
    bq.pop_front();
    bq.push_back(WheelEntry());
}
void TimingWheel::RunAfter(double delay, const Func &cb)
{
    CallbackEntryPtr cbEntry = std::make_shared<CallbackEntry>([cb]()
                                                               { cb(); });

    InsertEntry(delay, cbEntry);
}
void TimingWheel::RunAfter(double delay, Func &&cb)
{
    CallbackEntryPtr cbEntry = std::make_shared<CallbackEntry>([cb]()
                                                               { cb(); });
    InsertEntry(delay, cbEntry);
}
void TimingWheel::RunEvery(double interval, const Func &cb)
{
    CallbackEntryPtr cbEntry = std::make_shared<CallbackEntry>([this, cb, interval]() {
        cb();
        RunEvery(interval, cb);
    });
    InsertEntry(interval, cbEntry);
}
void TimingWheel::RunEvery(double interval, Func &&cb)
{
    CallbackEntryPtr cbEntry = std::make_shared<CallbackEntry>([this, cb, interval](){
        cb();
        RunEvery(interval, cb);
    });

    InsertEntry(interval, cbEntry);
}

void TimingWheel::InsertSecondEntry(uint32_t delay, EntryPtr entryPtr)
{
    wheels_[kTimingTypeSecond][delay - 1].emplace(entryPtr);
}
void TimingWheel::InsertMinuteEntry(uint32_t delay, EntryPtr entryPtr)
{
    auto mintue = delay / kTimingMintue;
    auto second = delay % kTimingMintue;
    CallbackEntryPtr newEntryPtr = std::make_shared<CallbackEntry>([this, second, entryPtr]()
                                                                   { InsertEntry(second, entryPtr); });
    wheels_[kTimingTypeMinute][mintue - 1].emplace(newEntryPtr);
}
void TimingWheel::InsertHourEntry(uint32_t delay, EntryPtr entryPtr)
{
    auto hour = delay / kTimingHour;
    auto second = delay % kTimingHour;
    CallbackEntryPtr newEntryPtr = std::make_shared<CallbackEntry>([this, second, entryPtr]()
                                                                   { InsertEntry(second, entryPtr); });
    wheels_[kTimingHour][hour - 1].emplace(newEntryPtr);
}
void TimingWheel::InsertDayEntry(uint32_t delay, EntryPtr entryPtr)
{
    auto day = delay / kTimingDay;
    auto second = delay % kTimingDay;
    CallbackEntryPtr newEntryPtr = std::make_shared<CallbackEntry>([this, second, entryPtr]()
                                                                   { InsertEntry(second, entryPtr); });
    wheels_[kTimingTypeHour][day - 1].emplace(newEntryPtr);
}
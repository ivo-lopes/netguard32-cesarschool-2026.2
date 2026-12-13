#include "netguard.hpp"

namespace ng {
void Range::add(int value) {
    if (!count || value < low) low = value;
    if (!count || value > high) high = value;
    ++count;
    sum += value;
}

int Range::mean() const {
    const int half = int(count) / 2;
    return count ? (sum + (sum < 0 ? -half : half)) / int(count) : 0;
}

LinkStats Diagnostics::stats() const {
    LinkStats s;
    for (int dbm : signal) if (dbm) s.signal.add(dbm);
    unsigned streak = 0;
    int previous = 0;
    for (int result : echoes) {
        if (result) ++s.completed;
        if (result > 0) {
            s.rtt.add(result - 1);
            if (previous > 0)
                s.variation.add(result > previous ? result - previous : previous - result);
        }
        streak = result < 0 ? streak + 1 : 0;
        if (streak > s.longestLoss) s.longestLoss = streak;
        previous = result;
    }
    return s;
}

void Observation::startGateway(Gateway state) {
    if (report_.end == End::running && report_.diagnostics.gateway == Gateway::idle)
        report_.diagnostics.gateway = state;
}

void Observation::recordSignal(uint32_t elapsed, int dbm) {
    if (report_.end != End::running || elapsed >= windowMs || dbm >= 0 || dbm < -127) return;
    auto &sample = report_.diagnostics.signal[elapsed / 1000];
    if (!sample) sample = int8_t(dbm);
}

void Observation::recordEcho(unsigned slot, int result) {
    if (report_.end != End::running || report_.diagnostics.gateway != Gateway::started ||
        slot >= echoSlots || result < -1 || result > int(echoTimeout) + 1) return;
    auto &sample = report_.diagnostics.echoes[slot];
    if (!sample) sample = int16_t(result);
}

bool Observation::receive(const Datagram &packet, uint32_t elapsed) {
    uint8_t categories = 0;
    if (report_.end != End::running || elapsed >= windowMs ||
        elapsed < report_.duration || !serviceResponse(packet, categories)) return false;

    report_.duration = elapsed;
    ++report_.total;
    size_t i = 0;
    while (i < report_.count && keys_[i] != packet.source) ++i;
    if (i == capacity) {
        ++report_.unassigned;
        return true;
    }
    Origin &origin = report_.origins[i];
    if (i == report_.count) {
        // A posição de inserção já define a ordem e o ID local.
        keys_[i] = packet.source;
        origin.first = elapsed;
        ++report_.count;
    }
    origin.last = elapsed;
    ++origin.messages;
    origin.bytes += packet.size;
    origin.categories |= categories;
    return true;
}

void Observation::finish(End reason, uint32_t elapsed) {
    if (report_.end != End::running || reason == End::running) return;
    if (reason == End::complete && elapsed < windowMs) reason = End::receiverLost;
    if ((reason == End::noReceiver || reason == End::wifiBeforeStart) && report_.total) reason = End::receiverLost;
    report_.end = reason;
    if (elapsed > windowMs) elapsed = windowMs;
    if (elapsed > report_.duration) report_.duration = elapsed;
    volatile uint32_t *p = keys_;
    for (size_t i = 0; i < capacity; ++i) p[i] = 0;
}

Decision Consent::poll(uint32_t elapsed, Key key, bool screenOk) {
    // A aprovação é um pulso, nunca uma autorização reutilizável.
    if (state_ != Decision::waiting)
        return state_ == Decision::approved ? Decision::blocked : state_;
    if (!screenOk || key == Key::fault) return state_ = Decision::blocked;
    if (elapsed >= 30000) return state_ = Decision::expired;
    if (raw_ != key) {
        raw_ = key;
        changed_ = elapsed;
    }
    if (elapsed - changed_ < 35) return state_;
    if (stable_ != raw_) {
        const Key previous = stable_;
        stable_ = raw_;
        if (stable_ == Key::released) {
            if (armed_ && previous == Key::confirm) return state_ = Decision::cancelled;
            armed_ = true;
        } else if (armed_) {
            down_ = changed_;
        }
    }
    if (armed_ && stable_ == Key::confirm && elapsed - down_ >= 2000)
        return state_ = Decision::approved;
    return state_;
}
} // namespace ng

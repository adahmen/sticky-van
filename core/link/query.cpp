#include "query.h"

namespace conn {

const char *outcome_name(Outcome outcome)
{
    switch (outcome) {
    case Outcome::Ok: return "ok";
    case Outcome::NotHeard: return "nicht gehört";
    case Outcome::ConnectFailed: return "keine Verbindung";
    case Outcome::NoData: return "keine Daten";
    case Outcome::Invalid: return "ungültig";
    case Outcome::NoValue: return "kein Messwert";
    case Outcome::Rejected: return "Befehl nicht angenommen";
    case Outcome::None: break;
    }
    return "-";
}

void Query::start(Transport &transport, Device device, const Mac &mac, uint8_t addr_type, uint32_t now_ms,
                  Limits limits)
{
    abort();
    result_ = Result{};
    result_.device = device;
    frame_.reset();
    connected_ = sent_ = has_notify_ = invalid_ = false;
    start_ms_ = now_ms;
    limits_ = limits;
    transport_ = &transport;
    if (!transport.connect(device, mac, addr_type, limits.connect_ms, now_ms)) {
        // Wird im nächsten poll() als Fehlschlag gemeldet.
        limits_.total_ms = 0;
    }
}

void Query::abort()
{
    if (transport_ != nullptr) transport_->disconnect();
    transport_ = nullptr;
}

bool Query::finish(Outcome outcome, uint32_t now_ms, Result &out)
{
    result_.outcome = outcome;
    result_.duration_ms = now_ms - start_ms_;
    abort();
    out = result_;
    return true;
}

// Ende ohne (weitere) Meldung: beim SuperSense gilt dann der gelesene Wert, aber
// nur, wenn der Weckbefehl noch hinausging.
bool Query::give_up(uint32_t now_ms, Result &out)
{
    if (result_.device == Device::SuperSense) {
        if (!sent_) return finish(Outcome::Rejected, now_ms, out);
        if (has_notify_ || result_.has_read) {
            result_.notified = has_notify_;
            result_.level = has_notify_ ? notify_ : result_.read;
            return finish(result_.level.value[0] == supersense::kNoValue ? Outcome::NoValue : Outcome::Ok,
                          now_ms, out);
        }
    }
    return finish(invalid_ ? Outcome::Invalid : Outcome::NoData, now_ms, out);
}

// SuperSense. Gelesen ist der gespeicherte Wert; als neue Messung zählt nur eine
// Meldung nach dem Weckbefehl.
void Query::on_data(const Event &event, uint32_t now_ms)
{
    supersense::Reading reading{};
    const bool valid = supersense::decode(event.data, event.length, reading);
    if (!event.from_read && !sent_) {  // nur fürs Log
        result_.early = true;
        result_.early_valid = valid;
        result_.early_level = reading;
    } else if (!valid) {
        invalid_ = true;
    } else if (event.from_read) {
        result_.has_read = true;
        result_.read = reading;
    } else {
        has_notify_ = true;
        notify_ = reading;
        result_.after_wake_ms = now_ms - sent_ms_;
    }
}

// Supervolt: Stücke sammeln. Ein ungültiger Rahmen wird verworfen; der nächste
// Befehl holt einen neuen.
void Query::on_frame_data(const Event &event, uint32_t now_ms, bool &complete)
{
    chunk_ms_ = now_ms;
    switch (frame_.add(event.data, event.length)) {
    case jbd::Frame::Ok:
        complete = jbd::decode(frame_.data(), frame_.size(), result_.battery);
        break;
    case jbd::Frame::Invalid:
        invalid_ = true;
        frame_.reset();
        break;
    case jbd::Frame::Incomplete: break;
    }
}

void Query::send_read(uint32_t now_ms)
{
    // Ein liegen gebliebener Anfang würde die neue Antwort verderben.
    if (frame_.size() > 0 && now_ms - chunk_ms_ >= kStaleMs) frame_.reset();
    sent_ms_ = now_ms;
    transport_->send(Command::JbdReadBasicInfo, now_ms);
}

bool Query::poll(uint32_t now_ms, Result &out)
{
    if (!active()) return false;
    if (limits_.total_ms == 0) return finish(Outcome::ConnectFailed, now_ms, out);
    Event event;
    while (transport_->poll(event, now_ms)) {
        switch (event.type) {
        case Event::Rejected:  // nur beim SuperSense ein Fehlschlag
            if (result_.device == Device::SuperSense) return finish(Outcome::Rejected, now_ms, out);
            break;
        case Event::Connected:
            if (connected_) break;
            connected_ = true;
            connected_ms_ = now_ms;
            if (result_.device == Device::SuperSense) {
                transport_->read_level(now_ms);
            } else {
                send_read(now_ms);
            }
            break;
        case Event::Failed:
            if (!connected_) return finish(Outcome::ConnectFailed, now_ms, out);
            return give_up(now_ms, out);
        case Event::Disconnected:
            if (!connected_) return finish(Outcome::ConnectFailed, now_ms, out);
            return give_up(now_ms, out);
        case Event::Data:
            if (!connected_) break;
            if (result_.device == Device::SuperSense) {
                on_data(event, now_ms);
                break;
            }
            {
                bool complete = false;
                on_frame_data(event, now_ms, complete);
                if (complete) return finish(Outcome::Ok, now_ms, out);
            }
            break;
        }
    }
    if (!connected_) {
        return now_ms - start_ms_ >= limits_.connect_ms ? finish(Outcome::ConnectFailed, now_ms, out) : false;
    }
    if (result_.device == Device::SuperSense) {
        if (!sent_ && now_ms - connected_ms_ >= kWakeAfterMs) {
            sent_ = true;
            sent_ms_ = now_ms;
            if (!transport_->send(Command::SuperSenseWake, now_ms)) return finish(Outcome::Rejected, now_ms, out);
        }
        // Eine Meldung nach dem Befehl beendet das Warten.
        if (sent_ && has_notify_) return give_up(now_ms, out);
    } else if (now_ms - sent_ms_ >= kResendMs) {
        send_read(now_ms);
    }
    return now_ms - start_ms_ >= limits_.total_ms ? give_up(now_ms, out) : false;
}

}  // namespace conn

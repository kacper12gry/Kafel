#include "usb.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/usbdevice_fs.h>
#include <sys/ioctl.h>
#include <unistd.h>

static_assert(sizeof(usbdevfs_urb) <= 256);

UsbTransport::~UsbTransport()
{
    if (m_fd < 0) return;
    if (m_listening) ::ioctl(m_fd, USBDEVFS_DISCARDURB, m_urb);
    if (m_claimed) ::ioctl(m_fd, USBDEVFS_RELEASEINTERFACE, &m_interface);
    ::close(m_fd);
}

int UsbTransport::open(const std::string &node)
{
    m_fd = ::open(node.c_str(), O_RDWR | O_CLOEXEC);
    if (m_fd < 0) return -errno;
    Bytes d(65536);
    const ssize_t n = ::read(m_fd, d.data(), d.size());
    if (n <= 0) return n < 0 ? -errno : -EIO;
    d.resize(size_t(n));
    if (!parse(d)) return -ENOTSUP;
    if (::ioctl(m_fd, USBDEVFS_CLAIMINTERFACE, &m_interface) != 0) return -errno;
    m_claimed = true;
    listen();
    return 0;
}

// Interfejs PTP (06/01/01) albo trzy potoki producenta – tak zgłasza się część telefonów z Androidem
bool UsbTransport::parse(const Bytes &d)
{
    int number = -1, rank = 0, best = 0, alternate = 0;
    unsigned in = 0, out = 0, event = 0;
    size_t packet = 0;
    const auto take = [&] {
        if (number < 0 || alternate != 0 || !in || !out || !event || !packet || rank <= best) return;
        best = rank; m_interface = number; m_in = in; m_out = out; m_event = event; m_packet = packet;
    };
    int configs = 0;
    for (size_t i = 0; i + 2 <= d.size() && d[i] >= 2 && i + d[i] <= d.size(); i += d[i]) {
        const uint8_t *p = d.data() + i;
        if (p[1] == 2 && ++configs > 1) break;                              // dalsze konfiguracje nie są aktywne
        if (p[1] == 4 && p[0] >= 9) {
            take();
            number = p[2]; alternate = p[3]; in = out = event = 0; packet = 0;
            rank = p[5] == 6 && p[6] == 1 && p[7] == 1 ? 2 : p[5] == 0xff && p[4] == 3 ? 1 : 0;
        } else if (p[1] == 5 && p[0] >= 7) {
            const unsigned type = p[3] & 3;
            if (type == 2 && (p[2] & 0x80)) { in = p[2]; packet = size_t(p[4] | p[5] << 8) & 0x7ff; }
            else if (type == 2) out = p[2];
            else if (type == 3 && (p[2] & 0x80)) event = p[2];
        }
    }
    take();
    return best > 0;
}

int UsbTransport::bulk(unsigned endpoint, uint8_t *data, size_t size, int timeoutMs)
{
    for (;;) {
        const size_t part = std::min(size, m_chunk);
        usbdevfs_bulktransfer t { endpoint, unsigned(part), unsigned(timeoutMs), data };
        const int n = ::ioctl(m_fd, USBDEVFS_BULK, &t);
        if (n >= 0) return n;
        if (errno == EINTR) continue;
        if (errno == ENOMEM && m_chunk > 16384) { m_chunk /= 2; continue; }  // jądro bierze ciągły blok pamięci
        if (errno == EPIPE) { const int e = errno; ::ioctl(m_fd, USBDEVFS_CLEAR_HALT, &endpoint); return -e; }
        return -errno;
    }
}

int UsbTransport::send(const uint8_t *data, size_t size, int timeoutMs)
{
    size_t done = 0;
    do {
        const int n = bulk(m_out, const_cast<uint8_t *>(data) + done, size - done, timeoutMs);
        if (n < 0) return n;
        if (n == 0 && size) return -EIO;
        done += size_t(n);
    } while (done < size);
    return int(done);
}

int UsbTransport::receive(uint8_t *data, size_t size, int timeoutMs) { return bulk(m_in, data, size, timeoutMs); }

bool UsbTransport::recover(int attempt)
{
    if (attempt > 1) return false;
    if (attempt == 0) {                                                     // „Device Reset Request” klasy PTP
        usbdevfs_ctrltransfer c { 0x21, 0x66, 0, uint16_t(m_interface), 0, 1000, nullptr };
        ::ioctl(m_fd, USBDEVFS_CONTROL, &c);
    } else {
        if (m_listening) { ::ioctl(m_fd, USBDEVFS_DISCARDURB, m_urb); void *u; ::ioctl(m_fd, USBDEVFS_REAPURBNDELAY, &u); m_listening = false; }
        if (::ioctl(m_fd, USBDEVFS_RESET, nullptr) != 0) return false;
        ::ioctl(m_fd, USBDEVFS_CLAIMINTERFACE, &m_interface);
        listen();
    }
    ::ioctl(m_fd, USBDEVFS_CLEAR_HALT, &m_out);
    ::ioctl(m_fd, USBDEVFS_CLEAR_HALT, &m_in);
    Bytes rest(16384);
    for (int i = 0; i < 4096 && bulk(m_in, rest.data(), rest.size(), 100) >= 0; ++i) {}      // niedokończona odpowiedź
    return true;
}

void UsbTransport::listen()
{
    auto *u = new (m_urb) usbdevfs_urb();
    u->type = USBDEVFS_URB_TYPE_INTERRUPT;
    u->endpoint = uint8_t(m_event);
    u->buffer = m_eventData;
    u->buffer_length = sizeof m_eventData;
    m_listening = ::ioctl(m_fd, USBDEVFS_SUBMITURB, u) == 0;
}

bool UsbTransport::event(Bytes *out)
{
    void *done = nullptr;
    if (!m_listening || ::ioctl(m_fd, USBDEVFS_REAPURBNDELAY, &done) != 0) return false;
    const auto *u = reinterpret_cast<const usbdevfs_urb *>(m_urb);
    const int status = u->status, size = u->actual_length;
    out->clear();
    if (status == 0) out->assign(m_eventData, m_eventData + std::max(0, size));
    m_listening = false;
    if (status == 0 || status == -EPIPE) {
        if (status) { unsigned e = m_event; ::ioctl(m_fd, USBDEVFS_CLEAR_HALT, &e); }
        listen();
    }
    return status == 0;
}

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

using Bytes = std::vector<uint8_t>;

// Łącze z urządzeniem PTP/MTP: dwa potoki danych i zdarzenia. Ujemny wynik to -errno.
class Transport
{
public:
    virtual ~Transport() = default;
    virtual int send(const uint8_t *data, size_t size, int timeoutMs) = 0;     // size = 0: pusty pakiet
    virtual int receive(uint8_t *data, size_t size, int timeoutMs) = 0;        // size: wielokrotność packet()
    virtual size_t packet() const = 0;
    virtual bool recover(int) { return false; }         // próba 0, 1…: przywrócenie urządzenia po przerwanej rozmowie
    virtual int eventFd() const { return -1; }          // poll(POLLOUT), potem event()
    virtual bool event(Bytes *) { return false; }
};

// Urządzenie USB przez usbfs (/dev/bus/usb/BBB/DDD), bez libusb.
class UsbTransport : public Transport
{
public:
    ~UsbTransport() override;
    int open(const std::string &node);                  // 0 albo -errno (EBUSY: używa go inny program)
    int send(const uint8_t *data, size_t size, int timeoutMs) override;
    int receive(uint8_t *data, size_t size, int timeoutMs) override;
    size_t packet() const override { return m_packet; }
    bool recover(int attempt) override;
    int eventFd() const override { return m_fd; }
    bool event(Bytes *out) override;

private:
    int bulk(unsigned endpoint, uint8_t *data, size_t size, int timeoutMs);
    bool parse(const Bytes &descriptors);
    void listen();
    int m_fd = -1, m_interface = -1;
    unsigned m_in = 0, m_out = 0, m_event = 0;
    size_t m_packet = 512, m_chunk = 128 * 1024;
    bool m_claimed = false, m_listening = false;
    alignas(8) uint8_t m_urb[256] = {};
    uint8_t m_eventData[64] = {};
};

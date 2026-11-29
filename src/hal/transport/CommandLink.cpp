#include <peakemi/hal/CommandLink.h>
#include <peakemi/hal/TransportFactory.h>

namespace peakemi::hal {

Result<std::string> CommandLink::send(const std::string& command,
                                      const std::optional<TransportDescriptor>& device,
                                      std::chrono::milliseconds timeout)
{
    ITransport* target = m_instrument.get();
    if (device) {
        // Opened once, and again only when the configuration names another.
        if (!m_device || !m_device->isOpen() || m_device->descriptor() != *device) {
            close();
            auto made = makeTransport(*device);
            if (!made) {
                return std::unexpected(made.error());
            }
            if (auto status = (*made)->open(); !status) {
                return fail(status.error().code,
                            "the command device " + device->displayName() +
                                " could not be opened: " + status.error().message());
            }
            m_device = std::move(*made);
        }
        target = m_device.get();
    }
    if (target == nullptr) {
        return fail(ErrorCode::NotConnected, "no instrument is connected to send commands to");
    }
    if (auto status = target->write(command); !status) {
        return std::unexpected(status.error());
    }
    if (command.find('?') == std::string::npos) {
        return std::string{};
    }
    const CancelToken cancel;
    return target->read(timeout, cancel);
}

void CommandLink::close()
{
    if (m_device) {
        m_device->close();
        m_device.reset();
    }
}

} // namespace peakemi::hal

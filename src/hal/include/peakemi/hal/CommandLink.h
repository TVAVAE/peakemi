#pragma once

#include <peakemi/core/Error.h>
#include <peakemi/core/ITransport.h>

#include <chrono>
#include <optional>
#include <string>
#include <utility>

namespace peakemi::hal {

/// Carries the operator's commands -- at a run's start and end, around each
/// sweep segment -- to where the run's configuration says: a device of their
/// own, a relay box on a COM port say, opened when first needed and kept
/// open; or, without one, the instrument's connection.
///
/// A command with a '?' is a query: its answer is read and handed back, which
/// is how an operator checks that the equipment did what was asked.
class CommandLink
{
public:
    CommandLink() = default;

    explicit CommandLink(TransportPtr instrument) : m_instrument{std::move(instrument)} {}

    void setInstrument(TransportPtr instrument) { m_instrument = std::move(instrument); }

    /// Sends @p command to @p device, or to the instrument when there is
    /// none. @return the answer to a query, empty for a command.
    [[nodiscard]] Result<std::string> send(const std::string& command,
                                           const std::optional<TransportDescriptor>& device,
                                           std::chrono::milliseconds timeout);

    /// Closes the command device, if one is open.
    void close();

private:
    TransportPtr m_instrument;
    TransportPtr m_device;
};

} // namespace peakemi::hal

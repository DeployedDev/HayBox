#ifndef _COMMS_N64BACKEND_HPP
#define _COMMS_N64BACKEND_HPP

#include "core/CommunicationBackend.hpp"
#include "joybus_n64.hpp"

/* Console commands are answered from the joybus pin interrupt (see joybus_n64.hpp), so unlike the
 * RP2040 version SendReport() never blocks: it only publishes the latest outputs. */
class N64Backend : public CommunicationBackend {
  public:
    N64Backend(
        InputState &inputs,
        InputSource **input_sources,
        size_t input_source_count,
        uint data_pin
    );
    CommunicationBackendId BackendId();
    void SendReport();

  private:
    N64Console _n64;
    n64_report_t _report;
};

#endif

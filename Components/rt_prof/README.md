# rt_prof component (ESP-IDF 5.5.x / ESP32-S3)

This component provides:
- Periodic/sporadic job timing statistics (`rt_job_*`).
- Deadline-miss and release-jitter counters.
- FreeRTOS run-time statistics reporting when enabled in sdkconfig.
- A five-output Dedicated GPIO bundle: STATUS0..STATUS3 and TRACE.
- Core-pinned GPIO bundle creation, self-test, and five-way update benchmark.

## Integration

Copy this folder to `components/rt_prof/`.

Add `rt_prof` to the `REQUIRES` or `PRIV_REQUIRES` list of the component that calls it.

The board wiring header must provide:
`PIN_RT_STATUS0`, `PIN_RT_STATUS1`, `PIN_RT_STATUS2`, `PIN_RT_STATUS3`, `PIN_RT_TRACE`.

Call `rt_gpio_init_on_core(APP_CORE)` from the boot sequence. All subsequent
`rt_status_write()` and `rt_trace_set()` calls must execute on the same core.
For the documented architecture, APP_CORE is 1.

Set `RT_CPU_MHZ` to the configured CPU frequency for benchmark ns conversion.
The default is 160 MHz, matching the reference document's configuration.

## Important

- Benchmark data is measured on the actual build/hardware; numbers in the reference
  document are not copied into this implementation.
- Dedicated GPIO self-test verifies the CPU-side bundle readback, not external LED
  wiring or voltage levels. Use a logic analyzer or LED for physical verification.
- The direct-register and standard GPIO variants are timed before the pins are routed
  to Dedicated GPIO. Dedicated variants are timed after bundle creation.
- The dedicated bundle is core-specific. Do not call status/trace functions from a task
  running on a different core.

# Collect Module Pin Map

This module is the first software baseline for pulse and smell collection.
Pulse collection is designed around a 500 Hz ADC ISR and a fixed 10 ms
`pulse_collect_process()` state-machine tick.

Hardware boundary: the pulse collection board only contains the cun/guan/chi
pulse ADC inputs, cuff pressure input, pump control, and vent valve control.
The MQ gas sensor and SHT40 are external smell-diagnosis interfaces on the main
controller or another module, not devices on the pulse collection board.

## Pulse Collection Board Pins

| Signal | Pin | Peripheral |
| --- | --- | --- |
| Cun pulse | P006 | ADC1 AN006 |
| Guan pulse | P007 | ADC1 AN007 |
| Chi pulse | P008 | ADC1 AN008 |
| Cuff pressure | P009 | ADC1 AN009 |
| Pump control | P704 | GPIO output, active high |
| Vent valve control | P500 | GPIO output, active high vent |

## External Smell-Diagnosis Interfaces

| Signal | Pin | Peripheral |
| --- | --- | --- |
| MQ gas sensor analog output | P003 | ADC0 AN003, raw ADC voltage only |
| SHT40 SCL | P515 | IIC2 SCL2 |
| SHT40 SDA | P514 | IIC2 SDA2 |

## FSP Setup

- Configure ADC1 group scan for AN006, AN007, AN008, and AN009.
- Trigger ADC1 at 500 Hz from GPT through ELC.
- Configure ADC0 AN003 for low-rate MQ136 sampling.
- Configure IIC2 on P515/P514 for SHT40.
- Configure P704 and P500 as GPIO output. `collect_board_init()` forces pump off, vent valve on, and keeps pump output inhibited.
- Do not edit `Debug/**/subdir.mk` by hand. Add `src/collect` to the e2studio project/FSP build and let generated makefiles update.

## Timing Contract

- ADC1 scan complete callback: 500 Hz, every 2 ms.
- `pulse_collect_process(now_ms)`: call every 10 ms.
- UI refresh: 10-20 Hz is enough.

The pressure IIR coefficients are tuned for the 10 ms process period. If the
process period is changed, retune the control/display filter coefficients too.

## Safety Contract

- Pump P704 is active high.
- Vent valve P500 is active high: high vents, low closes the vent path.
- `collect_board_output_inhibit()` and `collect_board_emergency_stop()` always
  force pump off and vent valve on.
- A new pulse collection starts inhibited. VENT and ZERO_CAL keep the pump
  locked out. The pump output is enabled only after pressure zero calibration
  passes the raw ADC window and noise checks.
- The ADC ISR performs fast raw ADC fault and 25 kPa pressure-limit checks, then
  latches a pending fault and forces emergency stop. The main 10 ms state
  machine consumes the pending fault and moves to the ERROR state.
- SETTLE and ACQUIRE check target overshoot with the faster of latest pressure
  and control-filter pressure. The first version reports an error instead of
  trimming pressure by brief venting.

## MQ136 Limit

The MQ136 module is powered from 5 V. Until the AO divider or clamp to the RA8
ADC range is confirmed, firmware must treat MQ136 as raw ADC only. Do not enable
H2S ppm or grade classification from this module yet.

## ADC Callback Contract

The ADC1 scan-complete callback should only read raw ADC values and pass them into the module:

```c
void adc1_callback(adc_callback_args_t * p_args)
{
    collect_pulse_raw_sample_t sample;

    if (ADC_EVENT_SCAN_COMPLETE != p_args->event)
    {
        return;
    }

    sample.cun = adc1_read_an006();
    sample.guan = adc1_read_an007();
    sample.chi = adc1_read_an008();
    sample.pressure = adc1_read_an009();
    pulse_collect_on_adc_sample_from_isr(&sample);
}
```

Filtering, display updates, feature extraction, and final diagnosis should run outside the ADC callback.

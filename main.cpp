
#include "hardware/adc.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "pico/time.h"
#include <limits>

constexpr uint ADC_BUFFER_CAPACITY = 1024;

constexpr uint LED_PIN_A = 16;
constexpr uint LED_PIN_B = 17;
constexpr uint ADC_PIN = 28;
constexpr uint ADC_CHANNEL = 2;
constexpr uint16_t ADC_THRESHOLD = 2048; // Half of the 12-bit ADC range.
constexpr int64_t ADC_SAMPLE_PERIOD_US = 125; // 8 kHz.


static uint16_t adc_buffer[ADC_BUFFER_CAPACITY];
static uint adc_read_index;
static uint adc_sample_count;

static uint count_125us = 0;
static uint64_t count_ms = 0;

static bool sample_adc(repeating_timer_t *timer)
{
	(void)timer;

	if (count_125us < std::numeric_limits<decltype(count_125us)>::max()) {
		count_125us++;
	}
    if (count_125us >= 8) {
        count_125us -= 8;
        if (count_ms < std::numeric_limits<decltype(count_ms)>::max()) {
            count_ms++;
        }
    }

    const uint16_t sample = adc_read();
	const uint write_index = (adc_read_index + adc_sample_count) % ADC_BUFFER_CAPACITY;
	adc_buffer[write_index] = sample;

	if (adc_sample_count == ADC_BUFFER_CAPACITY) {
		adc_read_index = (adc_read_index + 1) % ADC_BUFFER_CAPACITY;
	} else {
		++adc_sample_count;
	}

	return true;
}

static bool take_adc_sample(uint16_t *sample)
{
	// The timer IRQ can also move the read index when the buffer is full.
	const uint32_t interrupt_state = save_and_disable_interrupts();
	const bool has_sample = adc_sample_count != 0;
	if (has_sample) {
		*sample = adc_buffer[adc_read_index];
		adc_read_index = (adc_read_index + 1) % ADC_BUFFER_CAPACITY;
		--adc_sample_count;
	}
	restore_interrupts(interrupt_state);
	return has_sample;
}

int main()
{
	gpio_init(LED_PIN_A);
	gpio_init(LED_PIN_B);
	gpio_set_dir(LED_PIN_A, GPIO_OUT);
	gpio_set_dir(LED_PIN_B, GPIO_OUT);

	adc_init();
	adc_gpio_init(ADC_PIN);
	adc_select_input(ADC_CHANNEL);

	repeating_timer_t adc_timer;
	// A negative interval schedules each callback from the previous start time.
	if (!add_repeating_timer_us(-ADC_SAMPLE_PERIOD_US, sample_adc, NULL, &adc_timer)) {
		panic("Failed to start ADC sampling timer");
	}

    uint16_t sample = 0;
	while (true) {
		take_adc_sample(&sample);
        const bool is_high = sample >= ADC_THRESHOLD;
        gpio_put(LED_PIN_A, is_high);
        gpio_put(LED_PIN_B, (count_ms % 1000) < 500);
	}
}

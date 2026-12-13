
#include "hardware/adc.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"
#include "pico/time.h"
#include <limits>
#include <cmath>

constexpr float PI2 = 6.283185307179586476925286766559f;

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

static bool sample_adc(repeating_timer_t *timer)
{
	(void)timer;
	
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

float goertzel(int size, int16_t const *data, int sample_fq, int detect_fq)
{
	float omega = PI2 * detect_fq / sample_fq;
	float sine = sin(omega);
	float cosine = cos(omega);
	float coeff = cosine * 2;
	float q0 = 0;
	float q1 = 0;
	float q2 = 0;
	
	for (int i = 0; i < size; i++) {
		q0 = coeff * q1 - q2 + data[i];
		q2 = q1;
		q1 = q0;
	}
	
	float real = (q1 - q2 * cosine) / (size / 2.0);
	float imag = (q2 * sine) / (size / 2.0);
	
	return sqrt(real * real + imag * imag);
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
		sleep_ms(50);
		
		// take_adc_sample(&sample);
		// const bool is_high = sample >= ADC_THRESHOLD;
		// gpio_put(LED_PIN_A, is_high);
		// gpio_put(LED_PIN_B, (count_ms % 1000) < 500);
		
		int n = 0;
		static int16_t goertzel_buffer[ADC_BUFFER_CAPACITY];
		{
			const uint32_t interrupt_state = save_and_disable_interrupts();
			for (n = 0; n < adc_sample_count; ++n) {
				const uint read_index = (adc_read_index + n) % ADC_BUFFER_CAPACITY;
				goertzel_buffer[n] = adc_buffer[read_index] - ADC_THRESHOLD;
			}
			restore_interrupts(interrupt_state);
		}
		if (n < 3) {
			continue;
		}
		// Apply the symmetric Hann window after restoring interrupts.
		const float phase_step = PI2 / (n - 1);
		for (int i = 0; i < n; ++i) {
			const float weight = 0.5f * (1.0f - std::cos(phase_step * i));
			goertzel_buffer[i] = static_cast<int16_t>(std::lround(goertzel_buffer[i] * weight));
		}
		// Compensate for the mean window weight to preserve the amplitude scale.
		const float hann_gain = (n - 1) / (2.0f * n);
		float hz850 = goertzel(n, goertzel_buffer, 8000, 850) / hann_gain;
		float hz660 = goertzel(n, goertzel_buffer, 8000, 660) / hann_gain;
		gpio_put(LED_PIN_A, hz850 > 100);
		gpio_put(LED_PIN_B, hz660 > 100);
	}
}


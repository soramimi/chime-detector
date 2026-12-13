#ifdef CHIME_WIFI
#include "Multicast.h"
#endif
#include "NotificationGate.h"
#include "hardware/adc.h"
#include "hardware/sync.h"
#include "pico/stdlib.h"

constexpr uint LED_PIN_A = 16;
constexpr uint LED_PIN_B = 17;
constexpr uint ADC_PIN = 28;
constexpr uint ADC_CHANNEL = 2;
constexpr int64_t ADC_SAMPLE_PERIOD_US = 1000000 / ToneDetector::sampleRate;
constexpr uint ADC_BUFFER_CAPACITY = 1024;

static int16_t adc_buffer[ADC_BUFFER_CAPACITY];
static uint read_index;
static uint sample_count;
static bool overrun;
static ChimeDetector detector;
static NotificationGate gate;

static bool sample_adc(repeating_timer_t *)
{
	if (sample_count == ADC_BUFFER_CAPACITY) {
		// Discard the backlog rather than join samples across a discontinuity.
		sample_count = 0;
		overrun = true;
	}
	adc_buffer[(read_index + sample_count) % ADC_BUFFER_CAPACITY] = adc_read();
	++sample_count;
	return true;
}

static bool take_block(int16_t *block, bool &lost)
{
	const uint32_t interrupts = save_and_disable_interrupts();
	const bool ready = sample_count >= ToneDetector::hopSize;
	if (ready) {
		lost = overrun;
		overrun = false;
		for (int i = 0; i < ToneDetector::hopSize; ++i) {
			block[i] = adc_buffer[read_index];
			read_index = (read_index + 1) % ADC_BUFFER_CAPACITY;
		}
		sample_count -= ToneDetector::hopSize;
	}
	restore_interrupts(interrupts);
	return ready;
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

#ifdef CHIME_WIFI
	Multicast::init();
#endif
	repeating_timer_t timer;
	if (!add_repeating_timer_us(-ADC_SAMPLE_PERIOD_US, sample_adc, nullptr, &timer))
		panic("Failed to start ADC sampling timer");

	uint64_t endA = 0, endB = 0;
	while (true) {
#ifdef CHIME_WIFI
		Multicast::poll();
#endif
		int16_t block[ToneDetector::hopSize];
		bool lost;
		if (!take_block(block, lost)) {
			sleep_us(500);
			continue;
		}
		if (lost)
			detector.reset();

		ChimeType event = gate.update(detector.process(block));
		uint64_t now = time_us_64();
		if (event == ChimeType::Chime1)
			endA = now + 2000000;
		if (event == ChimeType::Chime2)
			endB = now + 2000000;
		gpio_put(LED_PIN_A, now < endA);
		gpio_put(LED_PIN_B, now < endB);
#ifdef CHIME_WIFI
		Multicast::notify(event);
#endif
	}
}

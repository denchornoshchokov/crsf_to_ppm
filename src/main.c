/**************************************************************
 *                    CRSF converter to PPM
 * 
 *               +-----------------------------+
 *            -- | 3.2  CPU: E8051          5V |----| +
 *            -- | 1.4  MCU: CH552T         G  |----| -
 *            -- | 1.5  PACKAGE: TSSOP-20  V33 | --
 *    CRSF_TX----| 1.6  FREQ: 24MHz        1.2 | --
 *    CRSF_RX----| 1.7                     1.3 | --
 *            -- | RST                     3.7 | --
 *    PPM_OUT----| 1.0                     3.6 | --
 *            -- | 1.1                     3.5 | --
 *            -- | 3.1                     3.4 | --
 *            -- | 3.0                     3.3 | --
 *               +-----------------------------+
 * ************************************************************
*/

#include <lint.h> 
#include <ch5xx.h>
#include <stdint.h>

// Pin definitions
#define PPM_OUT            P1_0
#define LED                P3_0
#define PPM_CHANNELS       10
#define PPM_FRAME_LENGTH   25000 // in microseconds
#define PPM_PULSE_LENGTH   300   // in microseconds
#define PPM_MIN            172
#define PPM_MAX            1811

// Timer definitions
#define FREQ_SYS 24000000
#define EXTERNAL_CRYSTAL 0
#define SBAUD1_VALUE 243 // Calculated value for 115200 baud in fast mode

volatile uint16_t ppmChannels[PPM_CHANNELS] = {1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500, 1500};
volatile uint8_t state = 0;
volatile uint8_t channel = 0;

// UART RX Buffer for CRSF
volatile uint8_t crsfBuffer[26];
volatile uint8_t crsfIndex = 0;
volatile uint8_t crsfFrameReady = 0;

void CfgFsys()
{
#if EXTERNAL_CRYSTAL == 1
	SAFE_MOD = 0x55;
	SAFE_MOD = 0xAA;
	CLOCK_CFG = CLOCK_CFG | bOSC_EN_XT;	  // Enable external crystal
	CLOCK_CFG = CLOCK_CFG & ~bOSC_EN_INT; // Turn off the internal crystal
#endif
	SAFE_MOD = 0x55;
	SAFE_MOD = 0xAA;
#if FREQ_SYS == 32000000
	CLOCK_CFG = CLOCK_CFG & ~MASK_SYS_CK_SEL | 0x07; // 32MHz
#elif FREQ_SYS == 24000000
	CLOCK_CFG = CLOCK_CFG & ~MASK_SYS_CK_SEL | 0x06; // 24MHz
#elif FREQ_SYS == 16000000
	CLOCK_CFG = CLOCK_CFG & ~MASK_SYS_CK_SEL | 0x05; // 16MHz
#elif FREQ_SYS == 12000000
	CLOCK_CFG = CLOCK_CFG & ~MASK_SYS_CK_SEL | 0x04; // 12MHz
#elif FREQ_SYS == 6000000
	CLOCK_CFG = CLOCK_CFG & ~MASK_SYS_CK_SEL | 0x03; // 6MHz
#elif FREQ_SYS == 3000000
	CLOCK_CFG = CLOCK_CFG & ~MASK_SYS_CK_SEL | 0x02; // 3MHz
#elif FREQ_SYS == 750000
	CLOCK_CFG = CLOCK_CFG & ~MASK_SYS_CK_SEL | 0x01; // 750KHz
#elif FREQ_SYS == 187500
	CLOCK_CFG = CLOCK_CFG & ~MASK_SYS_CK_SEL | 0x00; // 187.5MHz
#else
#warning FREQ_SYS invalid or not set
#endif

	SAFE_MOD = 0x00;
}

void Delay_ms(uint16_t ms) {
    uint16_t i, j;
    for (i = 0; i < ms; i++) {
        for (j = 0; j < 1200; j++) {
            __asm__("nop"); // No operation (1 cycle)
        }
    }
}

// Calculate total channel durations
uint16_t sumChannelDurations() {
    uint16_t sum = 0;
    for (uint8_t i = 0; i < PPM_CHANNELS; i++) {
        sum += (ppmChannels[i]); // Fix: subtract pulse length
    }
    return sum;
}

uint16_t fmap(uint16_t x, uint16_t in_min, uint16_t in_max, uint16_t out_min, uint16_t out_max) {
    // Use fixed-point arithmetic to improve precision
    return ((uint32_t)(x - in_min) * (out_max - out_min) / (in_max - in_min)) + out_min;
}

// Parse CRSF Data and update PPM channels
void parseCRSF() {
    if (crsfFrameReady) {
        crsfFrameReady = 0;

        uint16_t channels[16];
        uint8_t bitIndex = 0;
        for (uint8_t i = 0; i < 16; i++) {
            channels[i] = 0;
            for (uint8_t bit = 0; bit < 11; bit++) {
                channels[i] |= ((crsfBuffer[3 + (bitIndex / 8)] >> (bitIndex % 8)) & 1) << bit;
                bitIndex++;
            }
            if (i < PPM_CHANNELS) {
                ppmChannels[i] = fmap(channels[i], PPM_MIN, PPM_MAX, 988, 2012);
            }
        }
    }
}

// Timer1 interrupt handler for PPM generation
void Timer1_ISR(void) __interrupt(3) {
    if (state == 0) {
        PPM_OUT = 1; // Start PPM pulse
        state = 1;
        // Set timer for pulse width
        TH1 = (65536 - (FREQ_SYS / 12 / 1000000 * PPM_PULSE_LENGTH) >> 8) & 0xFF;
        TL1 = (65536 - (FREQ_SYS / 12 / 1000000 * PPM_PULSE_LENGTH)) & 0xFF;
    } else {
        PPM_OUT = 0; // End PPM pulse
        state = 0;
        if (channel < PPM_CHANNELS) {
            // Set timer for channel duration
            uint16_t channel_duration = ppmChannels[channel];
            TH1 = (65536 - (FREQ_SYS / 12 / 1000000 * (channel_duration - PPM_PULSE_LENGTH)) >> 8) & 0xFF;
            TL1 = (65536 - (FREQ_SYS / 12 / 1000000 * (channel_duration - PPM_PULSE_LENGTH))) & 0xFF;
            channel++;
        } else {
            // Set timer for frame length
            uint16_t frame_length = PPM_FRAME_LENGTH - sumChannelDurations() - (PPM_CHANNELS * PPM_PULSE_LENGTH);
            TH1 = (65536 - (FREQ_SYS / 12 / 1000000 * frame_length) >> 8) & 0xFF;
            TL1 = (65536 - (FREQ_SYS / 12 / 1000000 * frame_length)) & 0xFF;
            channel = 0;

            // Read and parse ELRS frame during sync gap
            LED = 0;
            IE_UART1 = 1; // Enable UART1 interrupt to read the next ELRS frame
            Delay_ms(7);
            parseCRSF(); // Parse the next ELRS frame
        }
    }
}

// UART1 RX Interrupt
void UART1_ISR(void) __interrupt(10) {
    if (U1RI) {
        U1RI = 0;
        uint8_t data = SBUF1;

        // Check for the start of a new frame
        if (crsfIndex == 0 && data != 0xC8) {
            return; // Ignore invalid header
        }

        // Store the byte in the buffer
        crsfBuffer[crsfIndex++] = data;

        // Check if the buffer is full
        if (crsfIndex >= sizeof(crsfBuffer)) {
            crsfIndex = 0;
            // Check if the first byte is 0xC8, the second byte is the payload length, and the third byte is the frame type
            if (crsfBuffer[0] == 0xC8 && crsfBuffer[2] == 0x16) {
                crsfFrameReady = 1;
                LED = 1; // Toggle LED to indicate frame reception
                IE_UART1 = 0; // Disable UART1 interrupt when frame is ready
            } else {
                // Reset the buffer if the frame is not valid
                crsfFrameReady = 0;
            }
        }
    }
}

// Initialize UART1 for CRSF
void UART1_Init() {
    SCON1 = 0x70;  // UART Mode 1, 8-bit data

    // Set the baud rate
    SBAUD1 = SBAUD1_VALUE;

    // Enable UART1
    EA = 1;             // Enable global interrupts
    IE_UART1 = 1;       // Enable UART1 interrupt
}

// Initialize Timer1 for PPM output
void Timer1_Init() {
    TMOD |= 0x10; // Timer1 Mode 1 (16-bit)
    TH1 = (65536 - (FREQ_SYS / 12 / 1000000 * PPM_PULSE_LENGTH) >> 8) & 0xFF;
    TL1 = (65536 - (FREQ_SYS / 12 / 1000000 * PPM_PULSE_LENGTH)) & 0xFF;
    ET1 = 1;      // Enable Timer1 Interrupt
    TR1 = 1;      // Start Timer1
}

// Main function
void main() {
    CfgFsys();
    LED = 0;
    PPM_OUT = 0;
    Delay_ms(7000);
    UART1_Init();  // Setup UART for CRSF
    // Wait for the first ELRS frame to be received and parsed
    while (!crsfFrameReady) {
    }
    // LED = 0;       // Turn off LED
    parseCRSF(); // Parse the first ELRS frame
    // Delay to ensure PPM generation starts in the middle of the sync gap
    Delay_ms(2);

    Timer1_Init(); // Setup Timer1 for PPM generation

    while (1) {
        // Main loop can be empty as the logic is handled in interrupts
    }
}

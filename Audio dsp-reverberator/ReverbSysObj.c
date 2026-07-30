#include "reverb.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

// Helper function untuk allocate delay line
static int delay_line_init(DelayLine *dl, int length) {
    dl->buffer = (float *)calloc(length, sizeof(float));
    if (dl->buffer == NULL) {
        return -1; // Allocation failed
    }
    dl->index = 0;
    dl->length = length;
    return 0;
}

// Helper function untuk free delay line
static void delay_line_free(DelayLine *dl) {
    if (dl->buffer != NULL) {
        free(dl->buffer);
        dl->buffer = NULL;
    }
    dl->index = 0;
    dl->length = 0;
}

// Helper function untuk read dari delay line dengan circular buffer
static float delay_line_read(DelayLine *dl, int offset) {
    int readIdx = dl->index - offset;
    while (readIdx < 0) {
        readIdx += dl->length;
    }
    return dl->buffer[readIdx];
}

// Helper function untuk write ke delay line
static void delay_line_write(DelayLine *dl, float value) {
    dl->buffer[dl->index] = value;
    dl->index = (dl->index + 1) % dl->length;
}

// All-pass filter implementation
static float reverb_allpass(ReverbSysObj *obj, float in, DelayLine *buf, int delay, float beta) {
    float xDelayed = delay_line_read(buf, delay);
    float yDelayed = buf->buffer[buf->index];
    float out = -beta * in + xDelayed + beta * yDelayed;
    delay_line_write(buf, out);
    return out;
}

// Inisialisasi default values
void reverb_init(ReverbSysObj *obj) {
    obj->SampleRate = 44100;
    obj->PreDelay = 0.05;
    obj->HighCutFrequency = 8000;
    obj->Diffusion = 0.7;
    obj->DecayFactor = 0.3;
    obj->HighFrequencyDamping = 0.001;
    obj->WetDryMix = 0.4;
    
    obj->pInternalFs = REVERB_INTERNAL_FS;
    obj->pOutputGain = 1.6;
    obj->pIsSetup = 0;
    
    // Initialize delay lines to NULL
    memset(&obj->pPreDelay, 0, sizeof(DelayLine));
    for (int i = 0; i < REVERB_NUM_AP_DEC; i++) {
        memset(&obj->pApDecBufs[i], 0, sizeof(DelayLine));
    }
    for (int i = 0; i < REVERB_NUM_TANK; i++) {
        memset(&obj->pTankTopBufs[i], 0, sizeof(DelayLine));
        memset(&obj->pTankBotBufs[i], 0, sizeof(DelayLine));
    }
}

// Setup function
void reverb_setup(ReverbSysObj *obj, double fs) {
    obj->SampleRate = fs;
    double fs_internal = obj->pInternalFs;
    
    // Cleanup existing buffers if any
    reverb_cleanup(obj);
    
    // PreDelay buffer
    int preDelayLen = (int)(obj->PreDelay * fs_internal);
    if (preDelayLen < 1) preDelayLen = 1;
    if (delay_line_init(&obj->pPreDelay, preDelayLen) != 0) return;
    
    // Low-pass filter coefficient
    double fc = obj->HighCutFrequency;
    if (fc > fs_internal / 2) fc = fs_internal / 2;
    obj->pLpAlpha = exp(-2.0 * M_PI * fc / fs_internal);
    obj->pLpState = 0;
    
    // Coefficients
    obj->pBeta = obj->Diffusion;
    obj->pDecayGain = 1.0 - obj->DecayFactor;
    obj->pPhi = obj->HighFrequencyDamping;
    obj->pKappa = obj->WetDryMix;
    obj->pOneMinusKappa = 1.0 - obj->WetDryMix;
    
    // All-pass decorrelation delays
    int apDelays[REVERB_NUM_AP_DEC] = REVERB_AP_DEC_DELAYS;
    for (int i = 0; i < REVERB_NUM_AP_DEC; i++) {
        obj->pApDecDelays[i] = apDelays[i];
        if (delay_line_init(&obj->pApDecBufs[i], apDelays[i]) != 0) return;
    }
    
    // Tank top delays
    int tankTopDelays[REVERB_NUM_TANK] = REVERB_TANK_TOP_DELAYS;
    for (int i = 0; i < REVERB_NUM_TANK; i++) {
        obj->pTankTopDelays[i] = tankTopDelays[i];
        if (delay_line_init(&obj->pTankTopBufs[i], tankTopDelays[i]) != 0) return;
    }
    obj->pTankTopLpState = 0;
    
    // Tank bottom delays
    int tankBotDelays[REVERB_NUM_TANK] = REVERB_TANK_BOT_DELAYS;
    for (int i = 0; i < REVERB_NUM_TANK; i++) {
        obj->pTankBotDelays[i] = tankBotDelays[i];
        if (delay_line_init(&obj->pTankBotBufs[i], tankBotDelays[i]) != 0) return;
    }
    obj->pTankBotLpState = 0;
    
    obj->pIsSetup = 1;
}

// Process function
void reverb_process(ReverbSysObj *obj, const float *x, float *y, int numSamples, int numChannels) {
    if (!obj->pIsSetup) {
        reverb_setup(obj, obj->SampleRate);
    }
    
    float beta = (float)obj->pBeta;
    float decayGain = (float)obj->pDecayGain;
    float phi = (float)obj->pPhi;
    float kappa = (float)obj->pKappa;
    float oneMinusKappa = (float)obj->pOneMinusKappa;
    float outputGain = (float)obj->pOutputGain;
    float alpha = (float)obj->pLpAlpha;
    
    for (int n = 0; n < numSamples; n++) {
        float xMono, xDryR, xDryL;
        
        // Stereo-to-Mono conversion
        if (numChannels == 2) {
            xMono = 0.5f * (x[n * 2] + x[n * 2 + 1]);
            xDryR = x[n * 2];
            xDryL = x[n * 2 + 1];
        } else {
            xMono = x[n];
            xDryR = x[n];
            xDryL = x[n];
        }
        
        // PreDelay
        float xPreDelayed = delay_line_read(&obj->pPreDelay, 0);
        delay_line_write(&obj->pPreDelay, xMono);
        
        // High-cut filter
        float xFiltered = (1.0f - alpha) * xPreDelayed + alpha * (float)obj->pLpState;
        obj->pLpState = xFiltered;
        
        // Decorrelation (4 all-pass filters)
        float signal = xFiltered;
        for (int i = 0; i < REVERB_NUM_AP_DEC; i++) {
            signal = reverb_allpass(obj, signal, &obj->pApDecBufs[i], obj->pApDecDelays[i], beta);
        }
        
        // Tank Top Path
        float topD1 = delay_line_read(&obj->pTankTopBufs[0], 0);
        float topD2 = delay_line_read(&obj->pTankTopBufs[2], 0);
        
        float topInput = signal + (topD2 * decayGain);
        delay_line_write(&obj->pTankTopBufs[0], topInput);
        
        float topLP = (1.0f - phi) * topD1 + phi * (float)obj->pTankTopLpState;
        obj->pTankTopLpState = topLP;
        
        float topAP = reverb_allpass(obj, topLP, &obj->pTankTopBufs[1], obj->pTankTopDelays[1], beta);
        delay_line_write(&obj->pTankTopBufs[2], topAP);
        
        float topD2_new = delay_line_read(&obj->pTankTopBufs[2], 0);
        
        // Tank Bottom Path
        float botD1 = delay_line_read(&obj->pTankBotBufs[0], 0);
        float botD2 = delay_line_read(&obj->pTankBotBufs[2], 0);
        
        float botInput = signal + (botD2 * decayGain);
        delay_line_write(&obj->pTankBotBufs[0], botInput);
        
        float botLP = (1.0f - phi) * botD1 + phi * (float)obj->pTankBotLpState;
        obj->pTankBotLpState = botLP;
        
        float botAP = reverb_allpass(obj, botLP, &obj->pTankBotBufs[1], obj->pTankBotDelays[1], beta);
        delay_line_write(&obj->pTankBotBufs[2], botAP);
        
        float botD2_new = delay_line_read(&obj->pTankBotBufs[2], 0);
        
        // Mix outputs
        float x3R = (topD2_new + botD2_new) / 2.0f * outputGain;
        float x3L = x3R;
        
        // Wet/Dry mix
        if (numChannels == 2) {
            y[n * 2] = oneMinusKappa * xDryR + kappa * x3R;
            y[n * 2 + 1] = oneMinusKappa * xDryL + kappa * x3L;
        } else {
            y[n] = oneMinusKappa * xDryR + kappa * x3R;
        }
    }
}

// Reset function
void reverb_reset(ReverbSysObj *obj) {
    if (obj->pIsSetup) {
        reverb_setup(obj, obj->SampleRate);
    }
}

// Cleanup function untuk free memory
void reverb_cleanup(ReverbSysObj *obj) {
    delay_line_free(&obj->pPreDelay);
    
    for (int i = 0; i < REVERB_NUM_AP_DEC; i++) {
        delay_line_free(&obj->pApDecBufs[i]);
    }
    
    for (int i = 0; i < REVERB_NUM_TANK; i++) {
        delay_line_free(&obj->pTankTopBufs[i]);
        delay_line_free(&obj->pTankBotBufs[i]);
    }
    
    obj->pIsSetup = 0;
}
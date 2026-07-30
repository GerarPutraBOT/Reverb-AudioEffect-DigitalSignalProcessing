#ifndef REVERB_H
#define REVERB_H

#include <stdint.h>

// Konstanta
#define REVERB_INTERNAL_FS 29761
#define REVERB_NUM_AP_DEC 4
#define REVERB_NUM_TANK 3
#define REVERB_AP_DEC_DELAYS {142, 107, 379, 277}
#define REVERB_TANK_TOP_DELAYS {4453, 1800, 3720}
#define REVERB_TANK_BOT_DELAYS {4217, 2656, 3163}

// Struktur untuk setiap delay line
typedef struct {
    float *buffer;
    int index;
    int length;
} DelayLine;

// Struktur utama Reverb
typedef struct {
    // Public parameters
    double SampleRate;
    double PreDelay;
    double HighCutFrequency;
    double Diffusion;
    double DecayFactor;
    double HighFrequencyDamping;
    double WetDryMix;
    
    // Internal state
    double pInternalFs;
    
    // PreDelay buffer
    DelayLine pPreDelay;
    
    // Low-pass filter state
    double pLpAlpha;
    double pLpState;
    
    // All-pass filters for decorrelation
    DelayLine pApDecBufs[REVERB_NUM_AP_DEC];
    int pApDecDelays[REVERB_NUM_AP_DEC];
    
    // Tank top path
    DelayLine pTankTopBufs[REVERB_NUM_TANK];
    int pTankTopDelays[REVERB_NUM_TANK];
    double pTankTopLpState;
    
    // Tank bottom path
    DelayLine pTankBotBufs[REVERB_NUM_TANK];
    int pTankBotDelays[REVERB_NUM_TANK];
    double pTankBotLpState;
    
    // Coefficients
    double pBeta;
    double pDecayGain;
    double pPhi;
    double pKappa;
    double pOneMinusKappa;
    double pOutputGain;
    
    // Setup flag
    int pIsSetup;
} ReverbSysObj;

// Function declarations
void reverb_init(ReverbSysObj *obj);
void reverb_setup(ReverbSysObj *obj, double fs);
void reverb_process(ReverbSysObj *obj, const float *x, float *y, int numSamples, int numChannels);
void reverb_reset(ReverbSysObj *obj);
void reverb_cleanup(ReverbSysObj *obj);

#endif // REVERB_H
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "Reverb.h"

int main() {
    printf("=== Reverb System Test ===\n\n");
    
    // Inisialisasi reverb
    ReverbSysObj reverb;
    reverb_init(&reverb);
    
    // Set parameters
    reverb.PreDelay = 0.05;
    reverb.Diffusion = 0.7;
    reverb.DecayFactor = 0.3;
    reverb.HighFrequencyDamping = 0.001;
    reverb.WetDryMix = 0.4;
    
    // Setup
    reverb_setup(&reverb, 44100.0);
    
    printf("Reverb initialized!\n");
    printf("Testing with 100 samples...\n\n");
    
    // Test processing
    int numSamples = 100;
    int numChannels = 2;
    
    float *input = (float *)malloc(numSamples * numChannels * sizeof(float));
    float *output = (float *)malloc(numSamples * numChannels * sizeof(float));
    
    // Generate test signal
    double fs = 44100.0;
    for (int i = 0; i < numSamples; i++) {
        double t = i / fs;
        float sample = 0.5f * (float)sin(2.0 * M_PI * 440.0 * t);
        input[i * 2] = sample;
        input[i * 2 + 1] = sample;
    }
    
    // Process
    reverb_process(&reverb, input, output, numSamples, numChannels);
    
    // Print results
    printf("First 10 output samples:\n");
    for (int i = 0; i < 10; i++) {
        printf("  Sample %2d: L=%8.4f, R=%8.4f\n", i, output[i * 2], output[i * 2 + 1]);
    }
    
    // Cleanup
    reverb_cleanup(&reverb);
    free(input);
    free(output);
    
    printf("\n=== Test Complete ===\n");
    return 0;
}
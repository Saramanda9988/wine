/* Shared by the AAudio Unix library entry points. */
void aaudio_midi_get_settings(unsigned int *rate, unsigned int *frames, aaudio_performance_mode_t *mode);
NTSTATUS aaudio_midi_init(void *args);
NTSTATUS aaudio_midi_release(void *args);
NTSTATUS aaudio_midi_notify_wait(void *args);
NTSTATUS aaudio_midi_out_message(void *args);
#ifdef _WIN64
NTSTATUS aaudio_wow64_midi_out_message(void *args);
#endif

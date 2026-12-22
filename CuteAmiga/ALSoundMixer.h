#pragma once

#include "ISound.h"
#include <vector>
#include <map>
#include "AL/alc.h"
#include "AL/al.h"

#include "ISoundNotification.h"

class OAWaveHDR : public IWaveHDR
{
public:
   ALuint buffer;
};


class ALSoundMixer : public ISound, public ISoundNotification
{
public:
   ALSoundMixer();
   virtual ~ALSoundMixer();

   // Interface ISoundNotification
   virtual void Mute(bool bMute);
   virtual bool IsMuted();
   virtual void SetVolume(float);
   virtual float GetVolume();
   virtual void Record(bool bOn);
   virtual bool IsRecordOn();

   // Interface ICfg
   virtual void SetDefaultConfiguration();
   virtual void SaveConfiguration(const char* config_name, const char* ini_file);
   virtual bool LoadConfiguration(const char* config_name, const char* ini_file);

   // Interface ISound
   virtual bool Init(int sample_rate, int sample_bits, int nb_channels);
   virtual void Reinit();
   virtual unsigned int GetMaxValue();
   virtual unsigned int GetMinValue();
   virtual unsigned int GetSampleRate();
   virtual unsigned int GetBitDepth();
   virtual unsigned int GetNbChannels();
   virtual void CheckBuffersStatus();

   virtual IWaveHDR* GetFreeBuffer();
   virtual void AddBufferToPlay(IWaveHDR*);

   virtual void SyncWithSound();

   virtual int GetQueuedBuffers();
   virtual int GetTargetBuffers() { return TARGET_BUFFERS_; }

   // Play other sound
   void AddWav(int id, const unsigned char * buffer, unsigned int size);
   void PlayWav(int wav_registered);


protected:
   // Sound values
   unsigned int sample_rate_;
   unsigned int sample_bits_;
   int nb_channels_;

   // Buffers to be filled
   static const unsigned int NB_BUFFERS_ = 25;
   // Buffer size : 10 ms at 44.1 kHz
   static const unsigned int NB_SAMPLES_ = 441;
   // Buffers kept in the queue (80 ms) : it hides the irregularities of the emulation thread
   static const unsigned int TARGET_BUFFERS_ = 8;

   void Restart(ALuint first_buffer);

   OAWaveHDR wav_buffers_list_[NB_BUFFERS_];
   //std::vector<IWaveHDR*> list_to_play_;
   IWaveHDR* last_used_buffer_;
   bool play_;

   // Wav registered
   typedef struct
   {
      ALuint buffer;

      unsigned int format;
      unsigned int channel;
      unsigned int bps;
      int samplerate;
      unsigned int size;
      char *data;

   } WavInfo;
   std::map <int, WavInfo> wav_list_;

   // Open AL related
   ALCdevice*     device_;
   ALCcontext*    context_;

   ALuint         buffers_[NB_BUFFERS_];
   ALuint         source_;
   ALenum         format_;
};


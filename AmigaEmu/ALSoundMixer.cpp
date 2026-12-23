#include <iostream>
#include <fstream>
#include <string.h>

#include "ALSoundMixer.h"

ALSoundMixer::ALSoundMixer():sample_rate_(0), 
   sample_bits_(0), 
   nb_channels_(0), 
   play_(false), 
   last_used_buffer_(nullptr), 
   device_(nullptr), 
   context_(nullptr),
   format_(AL_FORMAT_STEREO16),
   source_(0)
{
   device_ = alcOpenDevice(NULL);
   if (device_) 
   {
      context_ = alcCreateContext(device_, NULL);
      alcMakeContextCurrent(context_);
   }

   for (unsigned int i = 0; i < NB_BUFFERS_; i++)
   {
      wav_buffers_list_[i].data_ = nullptr;
      wav_buffers_list_[i].buffer_length_ = 0;
      wav_buffers_list_[i].status_ = IWaveHDR::UNUSED;
   }
   Init(44100, 16, 2);
}

ALSoundMixer::~ALSoundMixer()
{
   // Release loaded wav !

   alcMakeContextCurrent(NULL);
   alcDestroyContext(context_);
   if (device_ != nullptr)
   {
      alcCloseDevice(device_);
   }

   for (unsigned int i = 0; i < NB_BUFFERS_; i++)
   {
      delete []wav_buffers_list_[i].data_ ;
   }

}

///////////////////////////////////////////////////
// Interface ISound
bool ALSoundMixer::Init(int sample_rate, int sample_bits, int nb_channels)
{
   // Generate Buffers
   alcGetError(device_); // clear error code
   alGenBuffers(NB_BUFFERS_, buffers_);

   sample_rate_ = sample_rate;
   sample_bits_ = sample_bits;
   nb_channels_ = nb_channels;

   if (nb_channels_ == 2 && sample_bits_ == 16)
      format_ = AL_FORMAT_STEREO16;
   else if (nb_channels_ == 2 && sample_bits_ == 8)
      format_ = AL_FORMAT_STEREO8;
   else if (nb_channels_ == 1 && sample_bits_ == 16)
      format_ = AL_FORMAT_MONO16;
   else if (nb_channels_ == 1 && sample_bits_ == 8)
      format_ = AL_FORMAT_MONO8;

   for (unsigned int i = 0; i < NB_BUFFERS_; i++)
   {
      wav_buffers_list_[i].buffer = buffers_[i];
      wav_buffers_list_[i].status_ = IWaveHDR::UNUSED;
      delete[]wav_buffers_list_[i].data_;
      wav_buffers_list_[i].buffer_length_ = NB_SAMPLES_ * nb_channels * (sample_bits >> 3);
      wav_buffers_list_[i].data_ = new char[wav_buffers_list_[i].buffer_length_];
   }
   
   alGenSources(1, &source_);

   return true;
}

void ALSoundMixer::Reinit()
{

}

unsigned int ALSoundMixer::GetMaxValue()
{
   return (1 << (GetBitDepth())) - 1;
}

unsigned int ALSoundMixer::GetMinValue()
{
   return 0;
}

unsigned int ALSoundMixer::GetSampleRate()
{
   return sample_rate_;
}

unsigned int ALSoundMixer::GetBitDepth()
{
   return sample_bits_;
}

unsigned int ALSoundMixer::GetNbChannels()
{
   return nb_channels_;
}

void ALSoundMixer::CheckBuffersStatus()
{

}

IWaveHDR* ALSoundMixer::GetFreeBuffer()
{
   IWaveHDR* next_buffer = nullptr;

   // No audio device (e.g. headless / WSL without audio backend) : nothing to play on
   if (context_ == nullptr)
      return nullptr;

   ALint nb_processed_buffers = 0;
   alGetSourcei(source_, AL_BUFFERS_PROCESSED, &nb_processed_buffers);
   if (nb_processed_buffers < 0 || alGetError() != AL_NO_ERROR)
      nb_processed_buffers = 0;
   if (nb_processed_buffers > (ALint)NB_BUFFERS_)
      nb_processed_buffers = NB_BUFFERS_;
   ALuint buffer_to_remove[NB_BUFFERS_] ;

   alSourceUnqueueBuffers(source_, nb_processed_buffers, buffer_to_remove);

   for (int j = 0; j < nb_processed_buffers; j++)
   {
      for (auto& wav_index : wav_buffers_list_)
      {
         if (wav_index.buffer == buffer_to_remove[j])
         {
            if (next_buffer == nullptr)
            {
               next_buffer = &wav_index;
               wav_index.status_ = IWaveHDR::USED;
            }
            else
            {
               wav_index.status_ = IWaveHDR::UNUSED;
            }
         }
      }
   }
            
   if (next_buffer == nullptr)
   {
      for (auto& wav_index : wav_buffers_list_)
      {
         if (wav_index.status_ == IWaveHDR::UNUSED)
         {
            wav_index.status_ = IWaveHDR::USED;
            next_buffer = &wav_index;
            break;
         }
      }
   }
   return next_buffer;
}

void ALSoundMixer::AddBufferToPlay(IWaveHDR* new_buffer)
{
   OAWaveHDR* oal_wav = static_cast<OAWaveHDR*>(new_buffer);
   alBufferData(oal_wav->buffer, format_, oal_wav->data_, oal_wav->buffer_length_, sample_rate_);
   new_buffer->status_ = IWaveHDR::INQUEUE;

   ALint source_state = AL_STOPPED;
   alGetSourcei(source_, AL_SOURCE_STATE, &source_state);
   if (source_state == AL_PLAYING)
      alSourceQueueBuffers(source_, 1, &oal_wav->buffer);
   else
      Restart(oal_wav->buffer);
   alGetError();
}

// First buffer, or the queue ran dry (pause, slow host...) : put some silence before the sound, so that
// the queue is at its normal level at once instead of running dry again and again (crackles).
void ALSoundMixer::Restart(ALuint first_buffer)
{
   alSourceStop(source_);
   alSourcei(source_, AL_BUFFER, 0);      // Every buffer is removed from the queue

   unsigned int silences = 0;
   for (auto& wav : wav_buffers_list_)
   {
      if (wav.buffer == first_buffer || wav.status_ == IWaveHDR::USED)
         continue;
      wav.status_ = IWaveHDR::UNUSED;
      if (silences < TARGET_BUFFERS_ - 1)
      {
         memset(wav.data_, 0, wav.buffer_length_);
         alBufferData(wav.buffer, format_, wav.data_, wav.buffer_length_, sample_rate_);
         alSourceQueueBuffers(source_, 1, &wav.buffer);
         wav.status_ = IWaveHDR::INQUEUE;
         silences++;
      }
   }
   alSourceQueueBuffers(source_, 1, &first_buffer);
   alSourcePlay(source_);
   play_ = true;
}

int ALSoundMixer::GetQueuedBuffers()
{
   if (context_ == nullptr)
      return -1;
   ALint queued = 0, processed = 0;
   alGetSourcei(source_, AL_BUFFERS_QUEUED, &queued);
   alGetSourcei(source_, AL_BUFFERS_PROCESSED, &processed);
   return queued - processed;
}

void ALSoundMixer::SyncWithSound()
{
   // Wait until there's only xx buffer
}

void ALSoundMixer::SetDefaultConfiguration()
{
}

void ALSoundMixer::SaveConfiguration(const char* config_name, const char* ini_file)
{

}

bool ALSoundMixer::LoadConfiguration(const char* config_name, const char* ini_file)
{
   return true;
}

void ALSoundMixer::Mute(bool bMute)
{

}

bool ALSoundMixer::IsMuted()
{
   return false;
}

void ALSoundMixer::SetVolume(float vol)
{
   alSourcef(source_, AL_GAIN, (ALfloat)vol);
}

float ALSoundMixer::GetVolume()
{
   ALfloat vol;
   alGetSourcef(source_, AL_GAIN, &vol);
   return (float)vol;
}

void ALSoundMixer::Record(bool bOn)
{

}

bool ALSoundMixer::IsRecordOn()
{
   return false;
}


 bool isBigEndian()
{
   int a = 1;
   return !((char*)&a)[0];
}

int convertToInt(const unsigned char* buffer, int len)
{
   int a = 0;
   if (!isBigEndian())
      for (int i = 0; i < len; i++)
         ((char*)&a)[i] = buffer[i];
   else
      for (int i = 0; i < len; i++)
         ((char*)&a)[3 - i] = buffer[i];
   return a;
}

void ALSoundMixer::AddWav(int id, const unsigned char* databuffer, unsigned int buffersize)
{
   // Add new wav to wav buffer
   WavInfo info;
   
   info.channel = convertToInt(&databuffer[0x16], 2);
   info.samplerate = convertToInt(&databuffer[0x18], 4);
   info.bps = convertToInt(&databuffer[0x22], 2);
   info.size = convertToInt(&databuffer[0x28], 4);
   info.data = new char[info.size];
   memcpy(info.data, &databuffer[0x2C], info.size);

   if (info.channel == 1)
   {
      if (info.bps == 8)
      {
         info.format = AL_FORMAT_MONO8;
      }
      else {
         info.format = AL_FORMAT_MONO16;
      }
   }
   else {
      if (info.bps == 8)
      {
         info.format = AL_FORMAT_STEREO8;
      }
      else {
         info.format = AL_FORMAT_STEREO16;
      }
   }
   ALenum error;
   alGenBuffers((ALuint)1, &info.buffer);
   if ((error = alGetError()) != AL_NO_ERROR)
   {
   }

   alBufferData(info.buffer, info.format, info.data, info.size, info.samplerate);
   if ((error = alGetError()) != AL_NO_ERROR)
   {
   }
   wav_list_[id] = info;
}

void ALSoundMixer::PlayWav(int wav_registered)
{
   ALuint source;
   
   alGenSources((ALuint)1, &source);
   // check for errors

   alSourcef(source, AL_PITCH, 1);
   // check for errors
   alSourcef(source, AL_GAIN, 1);
   // check for errors
   alSource3f(source, AL_POSITION, 0, 0, 0);
   // check for errors
   alSource3f(source, AL_VELOCITY, 0, 0, 0);
   // check for errors
   alSourcei(source, AL_LOOPING, AL_FALSE);

   alSourcei(source, AL_BUFFER, wav_list_[wav_registered].buffer);

   ALenum error;
   alSourcePlay(source);
   if ((error = alGetError()) != AL_NO_ERROR)
   {
   }

   ALint source_state;
   alGetSourcei(source, AL_SOURCE_STATE, &source_state);
   // check for errors
   while (source_state == AL_PLAYING) {
      alGetSourcei(source, AL_SOURCE_STATE, &source_state);
      // check for errors
   }
/*   // cleanup context
   alDeleteSources(1, &source);
   alDeleteBuffers(1, &buffer);
   alcMakeContextCurrent(NULL);
   */
}

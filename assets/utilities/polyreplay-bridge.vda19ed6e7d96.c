/* PolyReplay libretro bridge. GPL-2.0-or-later, matching PCSX-ReARMed. */
#include <libretro.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static uint32_t frame[1024 * 512];
static int16_t audio_samples[8192 * 2];
static unsigned width=320,height=240,audio_count,pixel_format;
static uint16_t buttons[2];
static int16_t axes[2][4];
static int initialized,loaded;
static struct retro_system_av_info av;
static const struct retro_core_option_v2_definition *options;
static const struct retro_core_option_definition *options_v1;

static bool environment(unsigned command, void *data) {
  switch(command) {
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char**)data="/system"; return true;
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char**)data="/saves"; return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool*)data=true;return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: pixel_format=*(unsigned*)data;return pixel_format<=RETRO_PIXEL_FORMAT_RGB565;
    case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS: return true;
    case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned*)data=2;return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2: options=((struct retro_core_options_v2*)data)->definitions;return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL: options=((struct retro_core_options_v2_intl*)data)->us->definitions;return true;
    case RETRO_ENVIRONMENT_SET_CORE_OPTIONS: options_v1=data;return true;
    case RETRO_ENVIRONMENT_GET_VARIABLE: {
      struct retro_variable *v=data;v->value=NULL;
      if(!strcmp(v->key,"pcsx_rearmed_rgb32_output")){v->value="enabled";return true;}
      if(!strcmp(v->key,"pcsx_rearmed_memcard1")){v->value="libretro";return true;}
      if(!strcmp(v->key,"pcsx_rearmed_show_bios_bootlogo")){v->value="disabled";return true;}
      if(options)for(unsigned i=0;options[i].key;i++)if(!strcmp(options[i].key,v->key)){v->value=options[i].default_value;return v->value!=NULL;}
      if(options_v1)for(unsigned i=0;options_v1[i].key;i++)if(!strcmp(options_v1[i].key,v->key)){v->value=options_v1[i].default_value;return v->value!=NULL;}
      return false;
    }
    case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool*)data=false;return true;
    case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: av=*(struct retro_system_av_info*)data;return true;
    case RETRO_ENVIRONMENT_SET_GEOMETRY: av.geometry=*(struct retro_game_geometry*)data;return true;
    case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
    case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
    case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
    case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:return true;
    default:return false;
  }
}
static void video(const void *data,unsigned w,unsigned h,size_t pitch){
  if(!data||w>1024||h>512)return;
  width=w;height=h;
  for(unsigned y=0;y<h;y++){
    const uint8_t *line=(const uint8_t*)data+y*pitch;
    for(unsigned x=0;x<w;x++){
      uint32_t r,g,b;
      if(pixel_format==RETRO_PIXEL_FORMAT_XRGB8888){uint32_t v=((const uint32_t*)line)[x];r=v>>16&255;g=v>>8&255;b=v&255;}
      else {uint16_t v=((const uint16_t*)line)[x];if(pixel_format==RETRO_PIXEL_FORMAT_RGB565){r=(v>>11)*255/31;g=(v>>5&63)*255/63;b=(v&31)*255/31;}else{r=(v>>10&31)*255/31;g=(v>>5&31)*255/31;b=(v&31)*255/31;}}
      frame[y*w+x]=0xff000000u|(b<<16)|(g<<8)|r;
    }
  }
}
static size_t audio_batch(const int16_t *data,size_t count){size_t n=count;if(n>8192-audio_count)n=8192-audio_count;memcpy(audio_samples+audio_count*2,data,n*4);audio_count+=n;return count;}
static void audio_sample(int16_t l,int16_t r){int16_t s[2]={l,r};audio_batch(s,1);}
static void poll(void){}
static int16_t input(unsigned port,unsigned device,unsigned index,unsigned id){
  if(port>1)return 0;
  if(device==RETRO_DEVICE_JOYPAD)return id==RETRO_DEVICE_ID_JOYPAD_MASK?(int16_t)buttons[port]:(id<16&&(buttons[port]&(1u<<id))?1:0);
  if(device==RETRO_DEVICE_ANALOG&&index<2&&id<2)return axes[port][index*2+id];
  return 0;
}
void pr_free(void){if(loaded)retro_unload_game();loaded=0;if(initialized)retro_deinit();initialized=0;audio_count=0;memset(buttons,0,sizeof(buttons));memset(axes,0,sizeof(axes));}
int pr_load(const char *path){
  if(initialized)pr_free();
  retro_set_environment(environment);retro_set_video_refresh(video);retro_set_audio_sample(audio_sample);retro_set_audio_sample_batch(audio_batch);retro_set_input_poll(poll);retro_set_input_state(input);retro_init();initialized=1;
  retro_set_controller_port_device(0,RETRO_DEVICE_JOYPAD);retro_set_controller_port_device(1,RETRO_DEVICE_JOYPAD);
  struct retro_game_info game={path,NULL,0,NULL};loaded=retro_load_game(&game);if(loaded)retro_get_system_av_info(&av);return loaded;
}
void pr_frame(void){audio_count=0;if(loaded)retro_run();}
void *pr_pixels(void){return frame;}
unsigned pr_width(void){return width;}
unsigned pr_height(void){return height;}
void *pr_audio(void){return audio_samples;}
unsigned pr_audio_count(void){return audio_count;}
double pr_sample_rate(void){return av.timing.sample_rate;}
double pr_fps(void){return av.timing.fps;}
void pr_button(unsigned player,unsigned bit,unsigned down){if(player<2&&bit<16){if(down)buttons[player]|=1u<<bit;else buttons[player]&=~(1u<<bit);}}
void pr_analog(unsigned player,unsigned axis,int value){if(player<2&&axis<4)axes[player][axis]=(int16_t)(value<-32768?-32768:value>32767?32767:value);}
void pr_controller(unsigned player,unsigned analog){if(player<2)retro_set_controller_port_device(player,analog?RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_ANALOG,1):RETRO_DEVICE_JOYPAD);}
unsigned pr_save(void *data){if(!loaded)return 0;size_t size=retro_serialize_size();return !data?size:(retro_serialize(data,size)?size:0);}
int pr_restore(const void *data,unsigned size){if(!loaded||size!=retro_serialize_size()||!data||memcmp(data,"STv4 PCSX",9))return 0;return retro_unserialize(data,size);}
void pr_reset(void){if(loaded)retro_reset();}
void *pr_ram(void){return retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);}
unsigned pr_ram_size(void){return retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);}
void *pr_card(void){return retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);}
unsigned pr_card_size(void){return retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);}

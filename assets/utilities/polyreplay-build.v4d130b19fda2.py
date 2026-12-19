from pathlib import Path
import subprocess,sys,json,concurrent.futures,os
os.environ['SOURCE_DATE_EPOCH']='1793750400' # Fixed build timestamp for reproducible binaries.
import argparse
base=Path(__file__).resolve().parent
parser=argparse.ArgumentParser(description='Build pinned PCSX-ReARMed PolyReplay Worker core; no package install or network fetch.')
parser.add_argument('--emcc',required=True,help='Path to Emscripten 4.0.20 emcc.py')
parser.add_argument('--source',type=Path,default=base/'pcsx_rearmed',help='Extracted corresponding source directory')
parser.add_argument('--out',type=Path,default=base/'build',help='Build object and output directory')
args=parser.parse_args()
src=args.source.resolve();emcc=Path(args.emcc).resolve();out=args.out.resolve();out.mkdir(parents=True,exist_ok=True)
version=subprocess.check_output([sys.executable,str(emcc),'--version'],text=True)
if '4.0.20' not in version:raise SystemExit('Rebuild with pinned Emscripten 4.0.20.')
if not (src/'frontend/libretro.c').is_file():raise SystemExit('Extract pcsx-source.tar.gz first or set --source.')
files='''libpcsxcore/cdriso.c libpcsxcore/cdrom.c libpcsxcore/cdrom-async.c libpcsxcore/cheat.c libpcsxcore/database.c libpcsxcore/decode_xa.c libpcsxcore/mdec.c libpcsxcore/misc.c libpcsxcore/plugins.c libpcsxcore/ppf.c libpcsxcore/psxbios.c libpcsxcore/psxcommon.c libpcsxcore/psxcounters.c libpcsxcore/psxdma.c libpcsxcore/psxhw.c libpcsxcore/psxinterpreter.c libpcsxcore/psxmem.c libpcsxcore/psxevents.c libpcsxcore/r3000a.c libpcsxcore/sio.c libpcsxcore/spu.c libpcsxcore/gpu.c libpcsxcore/pad.c libpcsxcore/gte.c libpcsxcore/gte_nf.c libpcsxcore/gte_divider.c libpcsxcore/new_dynarec/emu_if.c plugins/dfsound/dma.c plugins/dfsound/freeze.c plugins/dfsound/registers.c plugins/dfsound/spu.c plugins/dfsound/out.c plugins/dfsound/nullsnd.c plugins/gpulib/gpu.c plugins/gpulib/vout_pl.c plugins/gpulib/prim.c plugins/gpu_neon/psx_gpu_if.c plugins/gpu_neon/psx_gpu/psx_gpu_simd.c frontend/cspace.c frontend/libretro.c frontend/main.c frontend/plugin.c'''.split()
files += [str(p.relative_to(src)).replace('\\','/') for p in sorted((src/'deps/libchdr/src').glob('*.c'))]
files += ['deps/libchdr/deps/lzma-26.02/src/LzmaDec.c','deps/libchdr/deps/zstd-1.5.7/zstddeclib.c','deps/libchdr/deps/miniz-3.1.2/miniz.c']
(src/'include/revision.h').write_text('#define REV "7b0e8f8-polyreplay-1"\n')
flags=['-O3','-msimd128','-ftree-vectorize','-fno-strict-aliasing','-ffast-math','-DNDEBUG','-DNO_DYLIB','-DNO_SOCKET','-DP_HAVE_MMAP=0','-DP_HAVE_POSIX_MEMALIGN=1','-DDISABLE_MEM_LUTS=0','-DDRC_DISABLE','-DGPU_NEON','-DHAVE_LIBRETRO','-DNO_FRONTEND','-DHAVE_CHD','-DUSE_MINIZ','-DHAVE_NO_LANGEXTRA','-DBUILTIN_GPU=neon','-D_FILE_OFFSET_BITS=64','-Iinclude','-Ideps/libretro-common/include','-Ideps/libchdr/include','-Ideps/libchdr/deps/miniz-3.1.2','-Ideps/libchdr/deps/lzma-26.02/include','-Wno-unused-function','-Wno-nonnull']
def compile(name):
  obj=out/(name.replace('/','_')+'.o')
  if obj.exists() and obj.stat().st_mtime>max((src/name).stat().st_mtime,Path(__file__).stat().st_mtime):return obj
  extra=[]
  if 'gpu_neon' in name:extra+=['-DNEON_BUILD','-DSIMD_BUILD','-DTEXTURE_CACHE_4BPP','-DTEXTURE_CACHE_8BPP']
  if 'psx_gpu_simd' in name:extra+=['-msse4.2']
  if name.endswith('/miniz.c'):extra+=['-DMINIZ_NO_STDIO','-DMINIZ_NO_DEFLATE_APIS','-DMINIZ_NO_ARCHIVE_APIS']
  proc=subprocess.run([sys.executable,str(emcc),*flags,*extra,'-c',name,'-o',str(obj)],cwd=src,text=True,capture_output=True)
  if proc.returncode:print(name,proc.stdout,proc.stderr,flush=True);raise RuntimeError(name)
  print(name,flush=True)
  return obj
with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:objects=list(pool.map(compile,files))
exports=['_pr_free','_pr_load','_pr_frame','_pr_pixels','_pr_width','_pr_height','_pr_audio','_pr_audio_count','_pr_sample_rate','_pr_fps','_pr_button','_pr_analog','_pr_controller','_pr_save','_pr_restore','_pr_reset','_pr_ram','_pr_ram_size','_pr_card','_pr_card_size','_malloc','_free']
cmd=[sys.executable,str(emcc),str(base/'bridge.c'),*[str(p) for p in objects],'-I'+str(src/'deps/libretro-common/include'),'-O3','-msimd128','-sMODULARIZE=1','-sEXPORT_NAME=PolyReplayCore','-sENVIRONMENT=worker,node','-sALLOW_MEMORY_GROWTH=1','-sINITIAL_MEMORY=67108864','-sMAXIMUM_MEMORY=268435456','-sSTACK_SIZE=2097152','-sFILESYSTEM=1','-lworkerfs.js','-sEXPORTED_FUNCTIONS='+json.dumps(exports),'-sEXPORTED_RUNTIME_METHODS='+json.dumps(['FS','WORKERFS','HEAPU8','HEAP16','HEAP32','UTF8ToString','stringToUTF8','lengthBytesUTF8']),'-o',str(out/'polyreplay-core.js')]
subprocess.run(cmd,check=True)
print('Built:',out/'polyreplay-core.wasm')

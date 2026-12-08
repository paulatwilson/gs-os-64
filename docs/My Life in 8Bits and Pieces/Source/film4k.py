import sys, asyncio, subprocess, os
from playwright.async_api import async_playwright
FPS=30
async def main(dur, out):
    n=int(round(dur*FPS))
    tmp=out.replace('.mp4','.part.mp4')
    ff=subprocess.Popen(['ffmpeg','-v','error','-y','-f','image2pipe','-framerate',str(FPS),'-c:v','mjpeg','-i','-',
        '-c:v','libx264','-crf','17','-preset','veryfast','-profile:v','high','-level','5.1','-pix_fmt','yuv420p',tmp],stdin=subprocess.PIPE)
    async with async_playwright() as p:
        b=await p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--allow-file-access-from-files'])
        pg=await b.new_page(viewport={'width':1920,'height':1080}, device_scale_factor=2)
        await pg.goto('file:///home/claude/w/intro.html'); await pg.wait_for_timeout(800)
        await pg.evaluate(f'window.END={dur}')
        for i in range(n):
            await pg.evaluate(f'render({i/FPS})')
            ff.stdin.write(await pg.screenshot(type='jpeg', quality=92))
        await b.close()
    ff.stdin.close(); assert ff.wait()==0
    os.rename(tmp,out)
asyncio.run(main(float(sys.argv[1]), sys.argv[2]))

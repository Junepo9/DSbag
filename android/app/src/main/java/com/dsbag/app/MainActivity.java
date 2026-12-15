package com.dsbag.app;
import android.app.Activity;
import android.content.Intent;
import android.graphics.*;
import android.net.Uri;
import android.os.Bundle;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.widget.Toast;
import java.io.*;
public class MainActivity extends Activity implements SurfaceHolder.Callback {
    static { System.loadLibrary("dsbag"); }
    private SurfaceView view;
    private native boolean nativeInit(byte[] romBytes);
    private native void nativeStepFrame();
    private native void nativeGetFrame(short[] outTop);
    private native void nativeSetKeys(int held);
    private final short[] frameBuf = new short[256*192];
    private volatile boolean running = false;
    private Thread emuThread;
    @Override protected void onCreate(Bundle s){ super.onCreate(s); view = new SurfaceView(this); view.getHolder().addCallback(this); setContentView(view); pickRom(); }
    private void pickRom(){
        Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        i.addCategory(Intent.CATEGORY_OPENABLE); i.setType("*/*");
        startActivityForResult(i, 42);
    }
    @Override protected void onActivityResult(int req,int res,Intent data){
        super.onActivityResult(req,res,data);
        if(req!=42||res!=RESULT_OK||data==null) return;
        Uri uri = data.getData();
        try (InputStream in = getContentResolver().openInputStream(uri)) {
            byte[] rom = readAll(in);
            if(nativeInit(rom)) startEmu(); else Toast.makeText(this,"Invalid ROM",Toast.LENGTH_LONG).show();
        } catch(Exception e){ Toast.makeText(this,"ROM read failed: "+e.getMessage(),Toast.LENGTH_LONG).show(); }
    }
    private static byte[] readAll(InputStream in) throws IOException {
        ByteArrayOutputStream o = new ByteArrayOutputStream(); byte[] b = new byte[8192]; int n;
        while((n=in.read(b))>0) o.write(b,0,n); return o.toByteArray();
    }
    private void startEmu(){
        running = true;
        emuThread = new Thread(() -> {
            while(running){
                nativeStepFrame();
                nativeGetFrame(frameBuf);
                drawFrame();
                try{ Thread.sleep(16); }catch(InterruptedException e){ break; }
            }
        });
        emuThread.start();
    }
    private void drawFrame(){
        Canvas c = view.getHolder().lockCanvas(); if(c==null) return;
        try{
            int w=c.getWidth(), h=c.getHeight();
            Bitmap bmp = Bitmap.createBitmap(256,192,Bitmap.Config.ARGB_8888);
            int[] px = new int[256*192];
            for(int i=0;i<px.length;i++){ short v=frameBuf[i]; int r=(v&31)<<3, g=((v>>5)&31)<<3, bl=((v>>10)&31)<<3; px[i]=0xFF000000|(r<<16)|(g<<8)|bl; }
            bmp.setPixels(px,0,256,0,0,256,192);
            Rect dst = new Rect(0,0,w,h);
            c.drawBitmap(bmp, null, dst, null);
        } finally { view.getHolder().unlockCanvasAndPost(c); }
    }
    @Override public void surfaceCreated(SurfaceHolder h){}
    @Override public void surfaceChanged(SurfaceHolder h,int f,int w,int ht){}
    @Override public void surfaceDestroyed(SurfaceHolder h){ running=false; }
    @Override protected void onDestroy(){ running=false; super.onDestroy(); }
}

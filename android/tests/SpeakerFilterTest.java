package org.iterum.ngage;

import java.util.Arrays;
import java.util.Random;

/** Pure JVM checks, no Android device needed. */
public final class SpeakerFilterTest {
    static void require(boolean v, String msg) { if (!v) throw new AssertionError(msg); }
    static short clip(double y) { return (short)Math.max(-32768, Math.min(32767, Math.round(y))); }
    static short[] ref(short[] x) {
        short[] out = new short[x.length];
        for (int i = 0; i < x.length; i++) {
            double y = 0;
            for (int k = 0; k < SpeakerFilter.TAPS && k <= i; k++) y += (double)SpeakerFilter.H[k] * x[i-k];
            out[i] = clip(y);
        }
        return out;
    }
    static void check(short[] a, short[] b, int tol) {
        require(a.length == b.length, "length");
        for (int i=0;i<a.length;i++) require(Math.abs(a[i]-b[i]) <= tol, "sample "+i+": "+a[i]+" != "+b[i]);
    }
    public static void main(String[] args) {
        short[] impulse = new short[1024]; impulse[0] = 16384;
        short[] h = impulse.clone(); SpeakerFilter f = new SpeakerFilter();
        f.apply(h,h.length,true); check(h,ref(impulse),1);
        Random r = new Random(626); short[] x = new short[2017];
        for (int i=0;i<x.length;i++) x[i]=(short)(r.nextInt(65536)-32768);
        short[] all=x.clone(); f.reset(); f.apply(all,all.length,true); check(all,ref(x),1);
        short[] blocks=new short[x.length]; f.reset();
        int pos=0; int[] lengths={1,127,480,3,256,512,39};
        for(int i=0;pos<x.length;i++) {
            int n=Math.min(lengths[i%lengths.length],x.length-pos);
            short[] z=Arrays.copyOfRange(x,pos,pos+n); f.apply(z,n,true);
            System.arraycopy(z,0,blocks,pos,n);pos+=n;
        }
        check(blocks,all,0);
        short[] clean=x.clone();f.reset();f.apply(clean,clean.length,false);check(clean,x,0);
        short[] transition = Arrays.copyOfRange(x,500,1000); f.reset();
        short[] prefix=Arrays.copyOfRange(x,0,500);f.apply(prefix,prefix.length,false);f.apply(transition,transition.length,true);
        // At end of crossfade, exact reference with previous clean history.
        check(Arrays.copyOfRange(transition,241,500),Arrays.copyOfRange(all,741,1000),1);
        short[] toClean = Arrays.copyOfRange(x,1000,1500);f.apply(toClean,toClean.length,false);
        check(Arrays.copyOfRange(toClean,241,500),Arrays.copyOfRange(x,1241,1500),0);
        f.reset(); short[] silence=new short[600];f.apply(silence,silence.length,true);check(silence,new short[600],0);
        // Benchmark only, not a guaranteed Android speed measurement.
        short[] block=new short[480]; for(int i=0;i<480;i++) block[i]=(short)r.nextInt();
        for(int i=0;i<100;i++){short[] z=block.clone();f.apply(z,z.length,true);}
        long start=System.nanoTime();for(int i=0;i<100;i++){short[] z=block.clone();f.apply(z,z.length,true);}
        System.out.printf("SpeakerFilter JVM: impulse, direct reference, chunking, clean, crossfades, reset PASS; 1s audio %.3f ms%n",(System.nanoTime()-start)/1e6);
    }
}

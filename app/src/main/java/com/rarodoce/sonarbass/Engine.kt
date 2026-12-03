package com.rarodoce.sonarbass

/** Ponte para o motor de áudio em C++ (entrada → efeitos → saída). */
object Engine {
    init { System.loadLibrary("sonarbass") }

    external fun nativeStart(inputId: Int, outputId: Int, bufferMul: Int, compat: Boolean): Boolean
    /** Bip de teste de 1 s na saída. */
    external fun nativeBeep()
    external fun nativeStop()
    /** JSON com todos os efeitos e parâmetros (fonte única da verdade: o C++). */
    external fun nativeDescribe(): String
    external fun nativeSetParam(fx: Int, param: Int, value: Float)
    external fun nativeSetOn(fx: Int, on: Boolean)
    external fun nativeSetOrder(order: IntArray)
    external fun nativeSetInput(gainDb: Float, channel: Int)
    external fun nativeSetMaster(db: Float)
    external fun nativeSetTunerMute(mute: Boolean)
    external fun nativeSetBpm(bpm: Float)
    /** [entrada, saída L, saída R, carga da CPU, medidor de cada efeito...] */
    external fun nativeReadMeters(out: FloatArray)
    /** Frequência detectada na entrada (Hz) ou 0 se não houver nota. */
    external fun nativeTuner(): Float
    external fun nativeLoadIR(data: FloatArray, sampleRate: Int)
    /** [taxa, burst, buffer, canais de entrada, id saída, id entrada, latência em décimos de ms] */
    external fun nativeStreamInfo(): IntArray
    /** Liga/desliga a gravação. */
    external fun nativeRecord(on: Boolean)
    /** Lê o que foi gravado: trincas (L, R com efeitos, sinal limpo). Retorna quantos floats. */
    external fun nativeRecRead(out: FloatArray): Int
}

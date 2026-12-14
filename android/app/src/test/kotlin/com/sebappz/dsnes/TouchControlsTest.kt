package com.sebappz.dsnes

import org.junit.Assert.assertEquals
import org.junit.Test

class TouchControlsTest {
    private fun bits(vararg b: Int) = b.fold(0) { m, x -> m or (1 shl x) }

    @Test
    fun dpadDirectionsFromAngle() {
        // 0 = right, 90 = down (screen coordinates).
        assertEquals(bits(TouchControls.RIGHT), TouchControls.dpadBits(0.0))
        assertEquals(bits(TouchControls.RIGHT), TouchControls.dpadBits(20.0))
        assertEquals(bits(TouchControls.RIGHT, TouchControls.DOWN), TouchControls.dpadBits(45.0))
        assertEquals(bits(TouchControls.DOWN), TouchControls.dpadBits(90.0))
        assertEquals(bits(TouchControls.LEFT), TouchControls.dpadBits(180.0))
        assertEquals(bits(TouchControls.LEFT), TouchControls.dpadBits(-180.0))
        assertEquals(bits(TouchControls.UP), TouchControls.dpadBits(-90.0))
        assertEquals(bits(TouchControls.UP, TouchControls.RIGHT), TouchControls.dpadBits(-45.0))
        assertEquals(bits(TouchControls.UP, TouchControls.LEFT), TouchControls.dpadBits(225.0))
        assertEquals(bits(TouchControls.RIGHT), TouchControls.dpadBits(350.0))
    }
}

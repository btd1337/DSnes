package com.sebappz.dsnes

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class RomFileTest {
    @Test
    fun acceptsTheExtensionsTheLibraryScans() {
        assertTrue(RomFile.isSupportedName("Game (USA).sfc"))
        assertTrue(RomFile.isSupportedName("Game.SMC"))
        assertTrue(RomFile.isSupportedName("Game.zip"))
    }

    @Test
    fun refusesWhatIsNotARom() {
        assertFalse(RomFile.isSupportedName("Game.srm"))
        assertFalse(RomFile.isSupportedName("manual.pdf"))
        assertFalse(RomFile.isSupportedName("movie.mp4"))
        assertFalse(RomFile.isSupportedName("noextension"))
    }

    @Test
    fun extensionIsLowerCaseAndEmptyWithoutADot() {
        assertEquals("sfc", RomFile.extension("A.SFC"))
        assertEquals("", RomFile.extension("noextension"))
    }
}

package com.sebappz.dsnes

/** What counts as a SNES ROM when another app hands DSnes a file. */
object RomFile {
    val EXTENSIONS = setOf("sfc", "smc", "zip")
    val IN_ZIP = setOf("sfc", "smc", "swc", "fig")

    fun extension(name: String): String = name.substringAfterLast('.', "").lowercase()

    fun isSupportedName(name: String): Boolean = extension(name) in EXTENSIONS
}

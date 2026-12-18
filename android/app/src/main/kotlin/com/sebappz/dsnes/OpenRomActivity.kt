package com.sebappz.dsnes

import android.app.Activity
import android.content.Intent
import android.os.Bundle

/**
 * Receives a ROM another app opens with VIEW and passes it to [MainActivity] in the task that
 * already runs it: CLEAR_TOP closes a game on top of it, and SINGLE_TOP gives the ROM to the
 * running instance, so a second game never stacks a second library and emulator.
 */
class OpenRomActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val uri = intent.data
        if (intent.action == Intent.ACTION_VIEW && uri != null) {
            startActivity(
                Intent(this, MainActivity::class.java)
                    .setAction(Intent.ACTION_VIEW)
                    .setData(uri)
                    .addFlags(
                        Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TOP or
                            Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_GRANT_READ_URI_PERMISSION,
                    ),
            )
        }
        finish()
    }
}

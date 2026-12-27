package com.dsh.recents;

import android.app.Activity;
import android.os.Bundle;

public class RecentsActivity extends Activity {
    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        try {
            Process p = Runtime.getRuntime().exec(new String[]{
                    "/product/bin/su", "-c",
                    "am start -n com.android.launcher3/com.android.quickstep.RecentsActivity"});
            p.waitFor();
        } catch (Exception e) {
            // ignore
        }
        finish();
    }
}

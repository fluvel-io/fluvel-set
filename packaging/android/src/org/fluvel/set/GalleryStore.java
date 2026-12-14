// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

package org.fluvel.set;

import android.content.ContentValues;
import android.content.Context;
import android.net.Uri;
import android.provider.MediaStore;

import java.io.OutputStream;

/** Adds an image to the gallery, through the MediaStore (Android 10 and above). */
public class GalleryStore
{
    public static boolean saveImage(Context context, byte[] data, String fileName)
    {
        ContentValues values = new ContentValues();

        values.put(MediaStore.Images.Media.DISPLAY_NAME, fileName);
        values.put(MediaStore.Images.Media.MIME_TYPE, "image/png");
        values.put(MediaStore.Images.Media.RELATIVE_PATH, "Pictures/Fluvel Set/");
        // Hidden from the other applications until the file is written.
        values.put(MediaStore.Images.Media.IS_PENDING, 1);

        Uri uri = null;

        try
        {
            uri = context.getContentResolver().insert(
                MediaStore.Images.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY),
                values);

            if (uri == null)
                return false;

            try (OutputStream output = context.getContentResolver().openOutputStream(uri))
            {
                output.write(data);
            }

            values.clear();
            values.put(MediaStore.Images.Media.IS_PENDING, 0);
            context.getContentResolver().update(uri, values, null, null);

            return true;
        }
        catch (Exception e)
        {
            if (uri != null)
                context.getContentResolver().delete(uri, null, null);

            return false;
        }
    }
}

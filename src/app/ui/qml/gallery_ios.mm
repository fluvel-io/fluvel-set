// SPDX-License-Identifier: CeCILL-2.1
// Copyright (C) 2010-2026 Fabien Bessy

#include <QFileInfo>
#include <QString>

#include <functional>
#include <utility>

#import <Foundation/Foundation.h>
#import <Photos/Photos.h>

namespace fluvel::gallery
{

// Adds the image to the photo library, asking for the permission the first time. The file
// is read before returning. done() is called on a thread of the system.
void addToPhotos(const QString& filePath, std::function<void(bool)> done)
{
    NSData* data = [NSData dataWithContentsOfFile:filePath.toNSString()];
    NSString* fileName = QFileInfo(filePath).fileName().toNSString();

    if (data == nil)
    {
        done(false);
        return;
    }

    auto callback = std::move(done);

    [PHPhotoLibrary requestAuthorizationForAccessLevel:PHAccessLevelAddOnly
                                               handler:^(PHAuthorizationStatus status) {
        if (status != PHAuthorizationStatusAuthorized &&
            status != PHAuthorizationStatusLimited)
        {
            callback(false);
            return;
        }

        [[PHPhotoLibrary sharedPhotoLibrary]
            performChanges:^{
                PHAssetResourceCreationOptions* options =
                    [[PHAssetResourceCreationOptions alloc] init];
                options.originalFilename = fileName;

                [[PHAssetCreationRequest creationRequestForAsset]
                    addResourceWithType:PHAssetResourceTypePhoto
                                   data:data
                                options:options];
            }
            completionHandler:^(BOOL success, NSError* error) {
                callback(success && error == nil);
            }];
    }];
}

} // namespace fluvel::gallery

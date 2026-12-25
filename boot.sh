#!/bin/sh
# the nili compiler is written in nili, so building it takes a nili that already runs. this fetches the released
# one named here into build/boot and checks its sha256.
# every release moves this one to it
version=0.7.3
name=nili-v$version
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) base=$name-linux-x86_64; file=$base.tar.gz; sum=e0b46af9d5f0d9e61f6e7728d37884cd01e20d782a407c4100d80f871d395207 ;;
    Linux-aarch64) base=$name-linux-arm64; file=$base.tar.gz; sum=0f45db2efe598b6cc62fcd8af39dc6db2df27c97d2f6803ed3d6497101b42d9d ;;
    Darwin-arm64) base=$name-macos-arm64; file=$base.tar.gz; sum=d3d49c457adb4ea4ab2c27e5293ae324aba0febd0514670c3f3b713ae7479946 ;;
    *_NT-*-x86_64) base=$name-windows-x86_64; file=$base.zip; sum=1d9a7b5efdedba744979b5e00e57cbcf2921a43d9231e8793bfc724f5340e202 ;;
    *)
        echo "there is no nili $version release for this system to start from. build one from the v0.3.0 tag, which" >&2
        echo "still has a compiler in c, build each tag after it with the one before up to v$version, and pass it:" >&2
        echo "make NILI=/path/to/nili" >&2
        exit 1 ;;
esac

dir=build/boot
mkdir -p $dir
curl -fsSL --retry 3 -o "$dir/$file" "https://github.com/nili-lang/nili/releases/download/v$version/$file" || {
    echo "cannot download $file. with a nili at hand: make NILI=/path/to/nili" >&2
    exit 1
}
if command -v sha256sum > /dev/null; then
    got=$(sha256sum < "$dir/$file")
else
    got=$(shasum -a 256 < "$dir/$file")
fi
if [ "${got%% *}" != "$sum" ]; then
    echo "$file is not the file that was released, its sha256 is ${got%% *}" >&2
    rm "$dir/$file"
    exit 1
fi
case $file in
    *.zip) unzip -qo "$dir/$file" -d $dir ;;
    *) tar xzf "$dir/$file" -C $dir ;;
esac
mv -f "$dir/$base"/nili* $dir/

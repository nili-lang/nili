#!/bin/sh
# the nili compiler is written in nili, so building it takes a nili that already runs. this fetches the released
# one named here into build/boot and checks its sha256.
# every release moves this one to it
version=0.7.9
name=nili-v$version
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) base=$name-linux-x86_64; file=$base.tar.gz; sum=ccef319229369494b3317ee12ffe636a2591c93b4933194f3159a4d2d53d45c0 ;;
    Linux-aarch64) base=$name-linux-arm64; file=$base.tar.gz; sum=38467fc156455a751bc9ef8b3fa070d748408b47952d237a7123617f947cab8b ;;
    Darwin-arm64) base=$name-macos-arm64; file=$base.tar.gz; sum=c378692174fdf8b0be4b81d85255914d436069026966d609129ec199511f9693 ;;
    *_NT-*-x86_64) base=$name-windows-x86_64; file=$base.zip; sum=8d4456dac22493209213b72c9bf86f4a6734c2adb78a0d1b398f53eaa11b0dcc ;;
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

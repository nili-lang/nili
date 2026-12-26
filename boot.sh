#!/bin/sh
# the nili compiler is written in nili, so building it takes a nili that already runs. this fetches the released
# one named here into build/boot and checks its sha256.
# every release moves this one to it
version=0.7.8
name=nili-v$version
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) base=$name-linux-x86_64; file=$base.tar.gz; sum=069eed72419fa54dff141803bcd993b43d1f70ae6aa6dfbca0c854a4d19e789a ;;
    Linux-aarch64) base=$name-linux-arm64; file=$base.tar.gz; sum=412f12a57e73a9e9df7e6f58873f07c6b27534299c6f0e4e860d88a940dcab75 ;;
    Darwin-arm64) base=$name-macos-arm64; file=$base.tar.gz; sum=e4a67e0a0dff375e2ce033b51cece5d719aa5a3db373637f61751f06d5f143b9 ;;
    *_NT-*-x86_64) base=$name-windows-x86_64; file=$base.zip; sum=668d9622ba96b9c77dbdf94d9c42bfd296831a04adda7589bcf50aa219291bc6 ;;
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

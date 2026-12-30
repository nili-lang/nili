#!/bin/sh
# the nili compiler is written in nili, so building it takes a nili that already runs. this fetches the released
# one named here into build/boot and checks its sha256.
# every release moves this one to it
version=0.8.4
name=nili-v$version
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) base=$name-linux-x86_64; file=$base.tar.gz; sum=d5aaa2d79706a373ed00948261c0000fb876d11c80e891c533e3c2d76ca51c95 ;;
    Linux-aarch64) base=$name-linux-arm64; file=$base.tar.gz; sum=f987f09a6036b83b243c33d918f88f5e8a596043008eea2e0a41f2ddfaa98f07 ;;
    Darwin-arm64) base=$name-macos-arm64; file=$base.tar.gz; sum=31f77a89ef6729bca175347d1e42dbcaa55cd1114992e685386c1fee1077b63a ;;
    *_NT-*-x86_64) base=$name-windows-x86_64; file=$base.zip; sum=f08229d3022e9e62ca99e9d60075be679edcd7aaec946f7fa1efa7632348839e ;;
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

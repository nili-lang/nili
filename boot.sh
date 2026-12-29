#!/bin/sh
# the nili compiler is written in nili, so building it takes a nili that already runs. this fetches the released
# one named here into build/boot and checks its sha256.
# every release moves this one to it
version=0.8.3
name=nili-v$version
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) base=$name-linux-x86_64; file=$base.tar.gz; sum=ebf10b76c5185393b16e5a4a3746fbd15cc2d46c70e6c5a0092df9c3a88db54e ;;
    Linux-aarch64) base=$name-linux-arm64; file=$base.tar.gz; sum=79039aac20ddb654f7ba68e61e7d925e4f3f2fa085b1164d3f4693e054043f37 ;;
    Darwin-arm64) base=$name-macos-arm64; file=$base.tar.gz; sum=aa5062552fbaeb1ce2181ac412283e6e348517366cf0393aaa08e8e3a5586c61 ;;
    *_NT-*-x86_64) base=$name-windows-x86_64; file=$base.zip; sum=f27cf58585138b317e38e0c31394f90d8595c6d4b2044ba97b5f7a2c9972c5ee ;;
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

#include "../src/GribTools.h"
int main()
{
    using namespace GribTools;
    QByteArray sample("GRIB\0\0\050\1",8);
    sample += QByteArray(28,0) + "7777";
    if (!completeEurosFile(sample + sample) || completeEurosFile(sample.left(39))
        || completeEurosFile(sample + "x") || completeEurosFile("<html>error</html>")) return 2;
    if (saildocs(4.9,52.1,5.6,53.0) != "send gfs:52N,53N,4E,6E|0.5,0.5|0,3..72|PRESS,WIND"
        || !saildocs(-3.2,-4.1,-1.3,-1.1).startsWith("send gfs:5S,1S,4W,1W|")
        || !saildocs(-179,0,179,1).isEmpty()
        || !saildocs(1,1,1,2).isEmpty()) return 1;
    QStringList paths;
    for (int i=0; i<20; ++i) paths = remember(paths,QString::number(i));
    paths = remember(paths,"12");
    return paths.size()!=15 || paths.first()!="12" || paths.count("12")!=1 || paths.contains("4");
}

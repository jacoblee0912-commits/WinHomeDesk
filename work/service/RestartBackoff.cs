using System;

internal sealed class RestartBackoff {
    int failures;
    internal DateTime NextAttempt=DateTime.MinValue;
    internal DateTime Started=DateTime.MinValue;
    internal void Reset(){failures=0;NextAttempt=DateTime.MinValue;Started=DateTime.MinValue;}
    internal int Failed(DateTime now){
        if(Started!=DateTime.MinValue&&now-Started>=TimeSpan.FromMinutes(1))failures=0;
        Started=DateTime.MinValue;
        int seconds=Math.Min(30,2<<Math.Min(failures,4));failures=Math.Min(failures+1,5);
        NextAttempt=now.AddSeconds(seconds);return seconds;
    }
}

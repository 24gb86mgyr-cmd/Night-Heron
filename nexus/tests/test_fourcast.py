import json
import sys
import threading
import time
import unittest
import urllib.request
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from nh_nexus.fourcast import Weather,Cache,build_record,coord,make_server,nws_url

POINT={"properties":{"gridId":"BOX","gridX":71,"gridY":91,"relativeLocation":{"properties":{"city":"South Boston","state":"MA"}}}}
def per(name,temp,day=True,pop=None):
    return {"name":name,"temperature":temp,"temperatureUnit":"F","isDaytime":day,
            "startTime":"2026-12-15T16:00:00-05:00","windDirection":"NW",
            "windSpeed":"12 mph","shortForecast":"Partly Cloudy","probabilityOfPrecipitation":{"value":pop}}
FC={"properties":{"periods":[per("Tuesday",41),per("Tuesday Night",29,False),per("Wednesday",36)]}}
HR={"properties":{"periods":[per("",38),per("",37)]}}
AL={"features":[]}
class TestFourcast(unittest.TestCase):
    def test_units_unknown_and_city(self):
        s=build_record("02129",POINT,FC,HR,AL,720,60,units="C")
        self.assertIn("L=South_Boston,MA",s)
        self.assertIn("N 3|",s)
        self.assertIn("D Tue|5|-2|-1|",s)
        self.assertIn("D Wed|2||-1|",s)
        self.assertIn("Q OK|0|60",s)
        self.assertTrue(s.endswith("E\n"))
        self.assertLessEqual(len(s.encode("ascii")),1024)
    def test_alert_unknown_and_stale(self):
        self.assertIn("Q UNKNOWN|-1|-1",build_record("GPS",POINT,FC,HR,None,10,0))
        self.assertIn("Q STALE|0|301",build_record("GPS",POINT,FC,HR,AL,10,301))
    def test_cache_bound_and_stale_fallback(self):
        now=[0]
        c=Cache(lambda:now[0],limit=2)
        self.assertEqual(c.get("a",10,30,lambda:1),(1,0,False))
        now[0]=11
        def fail(): raise OSError("offline")
        self.assertEqual(c.get("a",10,30,fail),(1,0,True))
        now[0]=31
        with self.assertRaises(OSError): c.get("a",10,30,fail)
        c.get("b",10,30,lambda:2);c.get("c",10,30,lambda:3)
        self.assertNotIn("a",c.rows)
    def test_weather_query_no_network(self):
        seen=[]
        def fetch(url):
            seen.append(url)
            if "/points/" in url:return POINT
            if "/alerts/" in url:return AL
            return HR if url.endswith("/hourly") else FC
        w=Weather({"02129":(42.36,-71.06)},fetch)
        self.assertIn("4C2 Z=02129",w.query({"zip":["02129"]}))
        self.assertEqual(len(seen),4)
        w.query({"zip":["02129"]});self.assertEqual(len(seen),4)
        for q in ({"zip":["00000"]},{"zip":["02129"],"lat":["0"],"lon":["0"]},{"lat":["nan"],"lon":["0"]},{"zip":["02129"],"units":["X"]}):
            with self.assertRaises(ValueError):w.query(q)
        self.assertEqual(coord(42.36012,-71.05891),(42.36,-71.06))
        with self.assertRaises(ValueError):nws_url("https://api.weather.gov.example.org/")
    def test_http_and_lan_policy(self):
        class Fake:
            def query(self,q):return "4C2 TEST\nE\n"
        with self.assertRaises(ValueError):make_server("0.0.0.0",0,[],Fake())
        with self.assertRaises(ValueError):make_server("10.0.0.1",0,[],Fake())
        with make_server("127.0.0.1",0,[],Fake()) as srv:
            t=threading.Thread(target=srv.serve_forever,daemon=True);t.start()
            try:
                url=f"http://127.0.0.1:{srv.server_port}/v1/4cast?zip=02129"
                with urllib.request.urlopen(url,timeout=3) as r:
                    self.assertEqual(r.read(),b"4C2 TEST\nE\n")
            finally:srv.shutdown();t.join()
    def test_zcta_tab_and_pipe_files(self):
        import tempfile,os
        from nh_nexus.fourcast import load_zcta
        rows=[("GEOID","ALAND","AWATER","ALAND_SQMI","AWATER_SQMI","INTPTLAT","INTPTLONG                                                                                                               "),
              ("02129","3561421","1468017","1.375","0.567","42.379692","-71.062561"),
              ("90210","26341843","27598","10.170","0.011","34.100517","-118.414712")]
        for d in ("\t","|"):
            with tempfile.NamedTemporaryFile("w",suffix=".txt",delete=False,encoding="utf-8") as f:
                f.write("\n".join(d.join(r) for r in rows)+"\n");name=f.name
            try:self.assertEqual(load_zcta(name),{"02129":(42.38,-71.06),"90210":(34.1,-118.41)})
            finally:os.unlink(name)
        with tempfile.NamedTemporaryFile("w",suffix=".txt",delete=False) as f:
            f.write("ZIP,LAT,LON\n02129,42,-71\n");name=f.name
        try:
            with self.assertRaises(ValueError):load_zcta(name)
        finally:os.unlink(name)
    def test_http_status_codes_for_adv(self):
        """Permanent answers are 400 (the ADV stops at once); pending/unavailable stay 503."""
        import urllib.error
        from nh_nexus.fourcast import AsyncWeather
        w=AsyncWeather(Weather({"02129":(42.36,-71.06)},lambda url:(_ for _ in ()).throw(OSError("offline"))))
        with make_server("127.0.0.1",0,[],w) as srv:
            t=threading.Thread(target=srv.serve_forever,daemon=True);t.start()
            def status(query):
                time.sleep(1.05)
                try:
                    with urllib.request.urlopen(f"http://127.0.0.1:{srv.server_port}/v1/4cast?{query}",timeout=3) as r:return r.status
                except urllib.error.HTTPError as e:return e.code
            try:
                self.assertEqual(status("zip=99999"),400)       # not in the ZCTA table
                self.assertEqual(status("zip=02129&units=K"),400)
                self.assertEqual(status("zip=02129&zip=02129"),400)
                self.assertEqual(status("zip"),400)              # malformed query string
                self.assertEqual(status("zip=02129"),503)        # valid but nothing cached yet
            finally:srv.shutdown();t.join()
if __name__=="__main__":unittest.main()

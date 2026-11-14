# Data Model Motolink Funzioni Singole

## Users
id UUID PK
email TEXT UNIQUE
name TEXT
hardware_version TEXT
created_at TIMESTAMP

## Devices
id UUID PK
user_id UUID FK
name TEXT
firmware_version TEXT
hardware_version TEXT

## UserFeatures
user_id UUID FK
feature_id TEXT PK
active BOOLEAN
expires_at TIMESTAMP

## FeaturesCatalog
feature_id TEXT PK
name TEXT
price_monthly NUMERIC
requires_hardware TEXT

## Rides
id UUID PK
device_id UUID FK
start_time TIMESTAMP
end_time TIMESTAMP
distance_km NUMERIC
gpx_data TEXT
mode TEXT

## Telematics
id UUID PK
ride_id UUID FK
timestamp TIMESTAMP
rpm INT
speed_kmh INT
temp_c INT
lean_angle FLOAT

## Groups
id UUID PK
name TEXT
owner_id UUID FK
max_members INT

## SafetyEvents
id UUID PK
device_id UUID FK
timestamp TIMESTAMP
event_type TEXT
data JSON

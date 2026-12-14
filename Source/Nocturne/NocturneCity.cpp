#include "NocturneCity.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NocturneAssets.h"

namespace
{
	constexpr int32 MaxLampLights = 40;
	constexpr int32 MaxNeonLights = 14;
	// Must match the colour table in the M_Neon material (Content/Python/nocturne_setup.py).
	const FLinearColor GNeonTints[5] =
	{
		FLinearColor(1.0f, 0.08f, 0.45f), FLinearColor(0.1f, 0.9f, 1.0f), FLinearColor(1.0f, 0.45f, 0.05f),
		FLinearColor(1.0f, 0.05f, 0.05f), FLinearColor(0.6f, 0.2f, 1.0f)
	};
	constexpr int32 LampsPerBlock = 8;

	struct FIsland { float Cx, Cy, Rx, Ry; };
	const FIsland GIslands[3] = { { 11.f, 26.f, 9.6f, 21.f }, { 32.5f, 26.f, 9.6f, 24.f }, { 53.5f, 26.f, 8.6f, 19.f } };

	struct FCrownBox { float Frac, Z0, Z1; };
	struct FCrown { const TCHAR* Mesh; int32 Num; FCrownBox Boxes[5]; };
	const FCrown GCrowns[] =
	{
		{ TEXT("SM_Crown_Parapet"), 1, { { 1.f, 0.f, 120.f } } },
		{ TEXT("SM_Crown_Spire"), 4, { { 0.8f, 0.f, 800.f }, { 0.55f, 800.f, 1500.f }, { 0.3f, 1500.f, 2400.f }, { 0.12f, 2400.f, 4000.f } } },
		{ TEXT("SM_Crown_Gable"), 4, { { 1.f, 0.f, 110.f }, { 0.75f, 110.f, 500.f }, { 0.5f, 500.f, 900.f }, { 0.28f, 900.f, 1250.f } } },
		{ TEXT("SM_Crown_Deco"), 5, { { 0.85f, 0.f, 600.f }, { 0.65f, 600.f, 1200.f }, { 0.45f, 1200.f, 1700.f }, { 0.28f, 1700.f, 2100.f }, { 0.05f, 2100.f, 3300.f } } },
		{ TEXT("SM_Crown_Dome"), 4, { { 1.f, 0.f, 150.f }, { 0.72f, 150.f, 700.f }, { 0.6f, 700.f, 1200.f }, { 0.35f, 1200.f, 1550.f } } },
		{ TEXT("SM_Crown_Clock"), 4, { { 1.f, 0.f, 120.f }, { 0.7f, 120.f, 1820.f }, { 0.45f, 1820.f, 2400.f }, { 0.2f, 2400.f, 3000.f } } },
	};
	enum { CrownParapet, CrownSpire, CrownGable, CrownDeco, CrownDome, CrownClock };

	const TCHAR* GNeonWords[] = { TEXT("SM_Neon_JAZZ"), TEXT("SM_Neon_CLUB"), TEXT("SM_Neon_BAR"), TEXT("SM_Neon_HOTEL"), TEXT("SM_Neon_DINER"), TEXT("SM_Neon_PAWN") };

	float YawOf(const FVector2D& Dir)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
	}
}

ANocturneCity::ANocturneCity()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	RootComponent = Root;

	// A small pool of real lights that hops between the street lamps nearest the camera.
	for (int32 Index = 0; Index < MaxLampLights; ++Index)
	{
		USpotLightComponent* Light = CreateDefaultSubobject<USpotLightComponent>(*FString::Printf(TEXT("LampLight%d"), Index));
		Light->SetupAttachment(Root);
		Light->SetMobility(EComponentMobility::Movable);
		Light->IntensityUnits = ELightUnits::Candelas;
		Light->Intensity = LampCandela;
		Light->LightColor = FColor(255, 160, 80);
		Light->AttenuationRadius = 3000.f;
		Light->OuterConeAngle = 64.f;
		Light->InnerConeAngle = 26.f;
		Light->CastShadows = false;
		Light->VolumetricScatteringIntensity = LampFogScattering;
		Light->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
		Light->SetVisibility(false);
		LampLights.Add(Light);
	}

	for (int32 Index = 0; Index < MaxNeonLights; ++Index)
	{
		UPointLightComponent* Light = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("NeonLight%d"), Index));
		Light->SetupAttachment(Root);
		Light->SetMobility(EComponentMobility::Movable);
		Light->IntensityUnits = ELightUnits::Candelas;
		Light->Intensity = NeonCandela;
		Light->AttenuationRadius = 2200.f;
		Light->SourceRadius = 60.f;
		Light->CastShadows = false;
		Light->VolumetricScatteringIntensity = NeonFogScattering;
		Light->SetVisibility(false);
		NeonLights.Add(Light);
	}
}

// ============================================================================ queries

FIntPoint ANocturneCity::CellAt(const FVector& P) const
{
	return FIntPoint(FMath::FloorToInt32((P.X - Origin.X) / Pitch), FMath::FloorToInt32((P.Y - Origin.Y) / Pitch));
}

FVector ANocturneCity::CellCenter(int32 X, int32 Y) const
{
	return FVector(Origin.X + (X + 0.5) * Pitch, Origin.Y + (Y + 0.5) * Pitch, 0.0);
}

int32 ANocturneCity::DistrictOfCell(int32 X, int32 Y) const
{
	if (X < 0 || Y < 0 || X >= CellsX || Y >= CellsY || Cells.Num() == 0)
	{
		return 0;
	}
	return Cells[Y * CellsX + X];
}

bool ANocturneCity::IsBlockCell(int32 X, int32 Y) const
{
	return DistrictOfCell(X, Y) != 0 && Reserved[Y * CellsX + X] == 0;
}

const TCHAR* ANocturneCity::DistrictName(int32 District)
{
	switch (District)
	{
	case 1: return TEXT("OLD QUARTER");
	case 2: return TEXT("THE SPIRES");
	case 3: return TEXT("IRONWORKS");
	default: return TEXT("THE NARROWS");
	}
}

// ============================================================================ build

void ANocturneCity::Build()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;

	Assets = UNocturneAssets::Get(this);
	if (!Assets)
	{
		return;
	}
	Kit = Assets->KitScale();
	bHasKit = Assets->HasKit();

	// The layout below is authored for a 64 x 52 grid.
	CellsX = 64;
	CellsY = 52;
	Origin = FVector2D(-CellsX * Pitch * 0.5, -CellsY * Pitch * 0.5);
	Cells.Init(0, CellsX * CellsY);
	Reserved.Init(0, CellsX * CellsY);
	CellLampFirst.Init(-1, CellsX * CellsY);

	FRandomStream R(Seed);
	BuildLayout(R);
	PlaceBridges();
	BuildLandmarks(R);     // reserves and squares off its cells before the ground is laid
	BuildGround();
	BuildBlocks(R);
	Commit();

	for (USpotLightComponent* Light : LampLights)
	{
		Light->SetIntensity(LampCandela);
		Light->SetVolumetricScatteringIntensity(LampFogScattering);
	}
}

void ANocturneCity::ForceLand(int32 X, int32 Y, int32 District)
{
	if (X >= 0 && Y >= 0 && X < CellsX && Y < CellsY)
	{
		Cells[Y * CellsX + X] = static_cast<uint8>(District);
	}
}

void ANocturneCity::BuildLayout(FRandomStream& R)
{
	for (int32 Y = 0; Y < CellsY; ++Y)
	{
		for (int32 X = 0; X < CellsX; ++X)
		{
			for (int32 Island = 0; Island < 3; ++Island)
			{
				const FIsland& I = GIslands[Island];
				const float Dx = FMath::Abs((X + 0.5f - I.Cx) / I.Rx);
				const float Dy = FMath::Abs((Y + 0.5f - I.Cy) / I.Ry);
				const float V = Dx * Dx * Dx + Dy * Dy * Dy;
				if (V < 0.92f + R.FRandRange(-0.1f, 0.1f))
				{
					Cells[Y * CellsX + X] = static_cast<uint8>(Island + 1);
				}
			}
		}
	}
}

void ANocturneCity::PlaceBridges()
{
	static const int32 Rows[3] = { 14, 26, 38 };
	for (int32 Pair = 0; Pair < 2; ++Pair)
	{
		const int32 D1 = Pair + 1;
		const int32 D2 = Pair + 2;
		for (const int32 K : Rows)
		{
			int32 Last[2] = { -1, -1 };
			int32 First[2] = { CellsX, CellsX };
			for (int32 RowIndex = 0; RowIndex < 2; ++RowIndex)
			{
				const int32 Y = K - 1 + RowIndex;
				for (int32 X = 0; X < CellsX; ++X)
				{
					const int32 D = DistrictOfCell(X, Y);
					if (D == D1) { Last[RowIndex] = FMath::Max(Last[RowIndex], X); }
					if (D == D2) { First[RowIndex] = FMath::Min(First[RowIndex], X); }
				}
			}
			const int32 A = FMath::Max(Last[0], Last[1]);
			const int32 B = FMath::Min(First[0], First[1]);
			if (A < 0 || B >= CellsX || B <= A + 1)
			{
				continue;
			}
			// Square off both shores so the approach street is complete on each side.
			for (int32 RowIndex = 0; RowIndex < 2; ++RowIndex)
			{
				const int32 Y = K - 1 + RowIndex;
				for (int32 X = FMath::Max(Last[RowIndex], 0); X <= A; ++X) { ForceLand(X, Y, D1); }
				for (int32 X = B; X <= FMath::Min(First[RowIndex], CellsX - 1); ++X) { ForceLand(X, Y, D2); }
			}

			const float X0 = Origin.X + (A + 1) * Pitch;
			const float X1 = Origin.X + B * Pitch;
			const float YLine = Origin.Y + K * Pitch;
			const float Length = X1 - X0;
			const int32 Segments = FMath::Max(1, FMath::RoundToInt32(Length / 6000.f));
			const float Seg = Length / Segments;
			const float Sx = Seg / 6000.f;
			for (int32 Index = 0; Index < Segments; ++Index)
			{
				const float Cx = X0 + (Index + 0.5f) * Seg;
				Props.FindOrAdd(TEXT("SM_Bridge")).Transforms.Add(FTransform(FRotator::ZeroRotator, FVector(Cx, YLine, 0.0), FVector(Sx * Kit, Kit, Kit)));
				AddBox(FVector(Cx, YLine, -80.0), FVector(Seg * 0.5, 1100.0, 80.0));
				AddBox(FVector(Cx, YLine, 2250.0), FVector(260.0 * Sx, 940.0, 150.0));
				for (const float Side : { -1.f, 1.f })
				{
					AddBox(FVector(Cx, YLine + Side * 940.0, 1300.0), FVector(320.0 * Sx, 220.0, 1300.0));
					AddBox(FVector(Cx, YLine + Side * 940.0, 3200.0), FVector(150.0, 120.0, 600.0));
				}
				if (!bHasKit)
				{
					AddSlab(Ground, FVector(Cx, YLine, -80.0), FVector(Seg * 0.5, 1100.0, 80.0));
				}
			}
		}
	}
}

void ANocturneCity::BuildGround()
{
	for (int32 Y = 0; Y < CellsY; ++Y)
	{
		int32 RunStart = -1;
		for (int32 X = 0; X <= CellsX; ++X)
		{
			const bool bLand = X < CellsX && IsLandCell(X, Y);
			if (bLand && RunStart < 0)
			{
				RunStart = X;
			}
			else if (!bLand && RunStart >= 0)
			{
				const float Len = (X - RunStart) * Pitch;
				const float Cx = Origin.X + RunStart * Pitch + Len * 0.5f;
				const float Cy = Origin.Y + (Y + 0.5f) * Pitch;
				AddSlab(Ground, FVector(Cx, Cy, -500.0), FVector(Len * 0.5, Pitch * 0.5, 500.0));
				RunStart = -1;
			}
		}
	}
}

void ANocturneCity::BuildLandmarks(FRandomStream& R)
{
	const float PlazaHalf = Pitch * 0.5f + BlockHalf;
	auto ReserveQuad = [this](int32 X, int32 Y, int32 District)
	{
		for (int32 Dy = -1; Dy <= 0; ++Dy)
		{
			for (int32 Dx = -1; Dx <= 0; ++Dx)
			{
				ForceLand(X + Dx, Y + Dy, District);
				Reserved[(Y + Dy) * CellsX + (X + Dx)] = 1;
			}
		}
	};
	const bool bStatue = Assets->Mesh(TEXT("SM_Statue")) != nullptr;
	auto AddStatue = [this, bStatue](const FVector& Loc, float Yaw)
	{
		if (bStatue)
		{
			const double H = Assets->Mesh(TEXT("SM_Statue"))->GetBounds().BoxExtent.Z * 2.0;
			AddProp(TEXT("SM_Statue"), Loc, Yaw, H > 1.0 ? 700.f / static_cast<float>(H) : 1.f);
		}
		else
		{
			AddProp(TEXT("SM_Gargoyle"), Loc, Yaw, 2.6f * Kit);
		}
		AddBoxBase(FVector2D(Loc.X, Loc.Y), Loc.Z, Loc.Z + 600.f, 110.f, 110.f);
	};

	// --- Old Quarter cathedral (front faces +X)
	{
		ReserveQuad(11, 26, 1);
		const FVector2D P(Origin.X + 11 * Pitch, Origin.Y + 26 * Pitch);
		AddSlab(Sidewalks, FVector(P.X, P.Y, 10.0), FVector(PlazaHalf, PlazaHalf, 10.0));
		AddProp(TEXT("SM_Cathedral"), FVector(P.X, P.Y, 20.0), 0.f, Kit);
		const float Z = 20.f;
		AddBoxBase(P + FVector2D(-500, 0), Z, Z + 3000, 3800, 1300);
		AddBoxBase(P + FVector2D(-500, 0), Z + 3000, Z + 3800, 3800, 650);
		AddBoxBase(P + FVector2D(-1200, 0), Z, Z + 2600, 800, 2200);
		AddBoxBase(P + FVector2D(3800, 0), Z, Z + 3400, 550, 850);
		AddBoxBase(P + FVector2D(-4350, 0), Z, Z + 2600, 1200, 1200);
		for (const float Side : { -1.f, 1.f })
		{
			const FVector2D T = P + FVector2D(3800, Side * 1500);
			AddBoxBase(T, Z, Z + 6200, 700, 700);
			AddBoxBase(T, Z + 6200, Z + 8200, 330, 330);
			AddBoxBase(T, Z + 8200, Z + 9600, 120, 120);
			AddStatue(FVector(P.X + 5600, P.Y + Side * 2600, Z), Side > 0 ? -160.f : 160.f);
		}
	}

	// --- The Spires: the great clock tower
	{
		ReserveQuad(33, 26, 2);
		const FVector2D P(Origin.X + 33 * Pitch, Origin.Y + 26 * Pitch);
		AddSlab(Sidewalks, FVector(P.X, P.Y, 10.0), FVector(PlazaHalf, PlazaHalf, 10.0));
		AddBuilding(P, 20.f, 3400.f, 3400.f, 40000.f, 1, R, TEXT("SM_Crown_Clock"));
		for (const float Sx : { -1.f, 1.f })
		{
			for (const float Sy : { -1.f, 1.f })
			{
				AddStatue(FVector(P.X + Sx * 5200, P.Y + Sy * 5200, 20.0), YawOf(FVector2D(Sx, Sy)));
			}
		}
	}

	// --- small plazas
	static const FIntPoint Plazas[] = { { 6, 16 }, { 15, 35 }, { 28, 12 }, { 37, 40 }, { 52, 20 } };
	for (const FIntPoint& Cell : Plazas)
	{
		if (IsLandCell(Cell.X, Cell.Y) && Reserved[Cell.Y * CellsX + Cell.X] == 0)
		{
			Reserved[Cell.Y * CellsX + Cell.X] = 1;
			const FVector C = CellCenter(Cell.X, Cell.Y);
			AddSlab(Sidewalks, FVector(C.X, C.Y, 10.0), FVector(BlockHalf, BlockHalf, 10.0));
			AddStatue(FVector(C.X, C.Y, 20.0), R.FRandRange(0.f, 360.f));
		}
	}

	// --- Ironworks dock cranes along the east shore (boom reaches out over the water)
	for (int32 Y = 0; Y < CellsY; ++Y)
	{
		for (int32 X = 0; X < CellsX; ++X)
		{
			if (DistrictOfCell(X, Y) == 3 && !IsLandCell(X + 1, Y) && Reserved[Y * CellsX + X] == 0 && R.FRand() < 0.55f)
			{
				Reserved[Y * CellsX + X] = 1;
				const FVector C = CellCenter(X, Y);
				AddSlab(Sidewalks, FVector(C.X, C.Y, 10.0), FVector(BlockHalf, BlockHalf, 10.0));
				const FVector Base(C.X + 800.0, C.Y, 20.0);
				AddProp(TEXT("SM_Crane"), Base, 0.f, Kit);
				AddBox(Base + FVector(1000.0, 0.0, 3090.0), FVector(3000.0, 120.0, 80.0));
				AddBox(Base + FVector(-700.0, 0.0, 1500.0), FVector(70.0, 650.0, 1500.0));
				AddBox(Base + FVector(700.0, 0.0, 1500.0), FVector(70.0, 650.0, 1500.0));
				AddProp(TEXT("SM_Smokestack"), FVector(C.X - 1900.0, C.Y + 1700.0, 20.0), 0.f, Kit);
				AddBoxBase(FVector2D(C.X - 1900.0, C.Y + 1700.0), 20.f, 7000.f, 300.f, 300.f);
			}
		}
	}
}

void ANocturneCity::BuildBlocks(FRandomStream& R)
{
	const float Lot = BlockHalf - SidewalkWidth;
	static const FVector2D Dirs[4] = { FVector2D(0, -1), FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0) };

	for (int32 Y = 0; Y < CellsY; ++Y)
	{
		for (int32 X = 0; X < CellsX; ++X)
		{
			if (!IsBlockCell(X, Y))
			{
				continue;
			}
			const int32 District = DistrictOfCell(X, Y);
			const FVector Centre3 = CellCenter(X, Y);
			const FVector2D C(Centre3.X, Centre3.Y);
			AddSlab(Sidewalks, FVector(C.X, C.Y, 10.0), FVector(BlockHalf, BlockHalf, 10.0));

			// Street lamps (two per side) and a few parked cars.
			CellLampFirst[Y * CellsX + X] = LampPoints.Num();
			for (const FVector2D& Dir : Dirs)
			{
				const FVector2D Tan(-Dir.Y, Dir.X);
				for (const float Offset : { -1500.f, 1500.f })
				{
					const FVector2D Base = C + Dir * (BlockHalf - 80.f) + Tan * Offset;
					AddProp(TEXT("SM_StreetLamp"), FVector(Base.X, Base.Y, 20.0), YawOf(Dir), Kit);
					LampPoints.Add(FVector(Base.X + Dir.X * 155.0, Base.Y + Dir.Y * 155.0, 590.0));
				}
				for (const float Offset : { -2350.f, -500.f, 500.f, 2350.f })
				{
					if (R.FRand() < 0.2f)
					{
						const FVector2D Spot = C + Dir * (BlockHalf + 150.f) + Tan * Offset;
						AddProp(TEXT("SM_Car|Parked"), FVector(Spot.X, Spot.Y, 0.0), YawOf(Tan) + (R.FRand() < 0.5f ? 180.f : 0.f), Kit);
					}
				}
			}

			// How deep inside its island this block sits: 1 at the centre, 0 at the shore.
			const FIsland& I = GIslands[District - 1];
			const float Dx = (X + 0.5f - I.Cx) / I.Rx;
			const float Dy = (Y + 0.5f - I.Cy) / I.Ry;
			const float Depth = 1.f - FMath::Clamp(FMath::Sqrt(Dx * Dx + Dy * Dy), 0.f, 1.f);

			// The starting rooftop: a flat-roofed tower next to the clock tower.
			if (X == 30 && Y == 26)
			{
				FVector Roof;
				AddBuilding(C, 20.f, Lot * 0.9f, Lot * 0.9f, 10000.f, 1, R, TEXT("SM_Crown_Parapet"), &Roof);
				SpawnLocation = Roof + FVector(0.0, 0.0, 150.0);
				continue;
			}

			if (District == 3)
			{
				const float Roll = R.FRand();
				if (Roll < 0.4f)
				{
					for (const float Side : { -1.f, 1.f })
					{
						const FVector2D W = C + FVector2D(0.f, Side * 1375.f);
						AddProp(TEXT("SM_Warehouse"), FVector(W.X, W.Y, 20.0), Side > 0 ? 180.f : 0.f, FVector(2500.f / 2000.f * Kit, 1225.f / 1200.f * Kit, Kit));
						AddBoxBase(W, 20.f, 1320.f, 2500.f, 1225.f);
					}
					continue;
				}
				if (Roll > 0.78f)
				{
					const FVector2D S1 = C + FVector2D(-1500.f, 1300.f);
					AddProp(TEXT("SM_Smokestack"), FVector(S1.X, S1.Y, 20.0), 0.f, Kit);
					AddBoxBase(S1, 20.f, 7000.f, 300.f, 300.f);
					const FVector2D B1 = C + FVector2D(1300.f, -1200.f);
					AddBuilding(B1, 20.f, 1250.f, 1300.f, R.FRandRange(1800.f, 3200.f), 2, R);
					continue;
				}
			}

			// Split the lot into 1, 2 or 4 buildings with alleys between them.
			int32 Nx = 1, Ny = 1;
			const float Roll = R.FRand();
			if (District == 1) { if (Roll < 0.45f) { Nx = 2; Ny = 2; } else if (Roll < 0.8f) { (R.FRand() < 0.5f ? Nx : Ny) = 2; } }
			else if (District == 2) { if (Roll > 0.85f) { Nx = 2; Ny = 2; } else if (Roll > 0.5f) { (R.FRand() < 0.5f ? Nx : Ny) = 2; } }
			else { (R.FRand() < 0.5f ? Nx : Ny) = 2; }

			const float Hx = (Lot - 150.f * (Nx - 1)) / Nx;
			const float Hy = (Lot - 150.f * (Ny - 1)) / Ny;
			for (int32 Ix = 0; Ix < Nx; ++Ix)
			{
				for (int32 Iy = 0; Iy < Ny; ++Iy)
				{
					const FVector2D Sub = C + FVector2D(Nx == 1 ? 0.f : (Ix == 0 ? -1.f : 1.f) * (Hx + 150.f), Ny == 1 ? 0.f : (Iy == 0 ? -1.f : 1.f) * (Hy + 150.f));
					float Height;
					int32 Style;
					if (District == 1)
					{
						Style = 0;
						Height = FMath::Lerp(2600.f, 6500.f, Depth) * R.FRandRange(0.7f, 1.3f);
						if (R.FRand() < 0.06f) { Height = R.FRandRange(9000.f, 12500.f); }
					}
					else if (District == 2)
					{
						Style = 1;
						Height = FMath::Min(FMath::Lerp(7000.f, 24000.f, FMath::Pow(Depth, 1.3f)) * R.FRandRange(0.75f, 1.3f), 32000.f);
					}
					else
					{
						Style = 2;
						Height = R.FRandRange(2000.f, 4600.f);
					}
					const float Bx = Hx * R.FRandRange(0.9f, 1.f);
					const float By = Hy * R.FRandRange(0.9f, 1.f);
					AddBuilding(Sub, 20.f, Bx, By, Height, Style, R);
					AddDressing(Sub, 20.f, Bx, By, Height, Style, C, R);
				}
			}
		}
	}
}

void ANocturneCity::AddBuilding(const FVector2D& C, float BaseZ, float Hx, float Hy, float TargetH, int32 Style, FRandomStream& R, const TCHAR* ForceCrown, FVector* OutRoof)
{
	static const TCHAR* Bases[3] = { TEXT("SM_Base_Arcade"), TEXT("SM_Base_Deco"), TEXT("SM_Base_Arcade") };
	const TCHAR* Mid = TEXT("SM_Mid_Plain");
	if (Style == 0) { Mid = R.FRand() < 0.6f ? TEXT("SM_Mid_Buttress") : TEXT("SM_Mid_Plain"); }
	else if (Style == 1) { Mid = R.FRand() < 0.65f ? TEXT("SM_Mid_Deco") : TEXT("SM_Mid_Buttress"); }

	// Per-building facade data read by the window shader: seed, share of lit windows, stone brightness.
	const float Data[3] = { R.FRand(), Style == 1 ? R.FRandRange(0.25f, 0.6f) : R.FRandRange(0.12f, 0.42f), R.FRandRange(0.7f, 1.25f) };

	const float MinHalf = FMath::Min(Hx, Hy);
	const float ZS = FMath::Clamp(MinHalf / 1200.f, 1.f, 1.6f);
	const float BaseH = 1200.f * ZS;
	const float MidH = 1600.f * ZS;

	int32 Tiers = 1;
	if (Style == 1) { Tiers = TargetH > 17000.f ? 3 : (TargetH > 9500.f ? 2 : 1); }
	else if (Style == 0) { Tiers = TargetH > 7000.f ? 2 : 1; }

	float Z = BaseZ;
	float T = 1.f;
	float TierStart = Z;
	AddModule(Bases[Style], FVector(C.X, C.Y, Z), Hx, Hy, ZS, Data);
	Z += BaseH;

	const float Body = FMath::Max(TargetH - BaseH, MidH);
	const bool bGargoyles = bHasKit && Style != 2 && R.FRand() < (Style == 0 ? 0.5f : 0.25f);
	const bool bHdGargoyle = Assets->Mesh(TEXT("SM_GargoyleHD")) != nullptr;
	auto Gargoyles = [&](float AtZ, float Half_X, float Half_Y)
	{
		if (!bGargoyles) { return; }
		for (const float Sx : { -1.f, 1.f })
		{
			for (const float Sy : { -1.f, 1.f })
			{
				const FVector Loc(C.X + Sx * (Half_X - 70.f), C.Y + Sy * (Half_Y - 70.f), AtZ);
				if (bHdGargoyle)
				{
					const double H = Assets->Mesh(TEXT("SM_GargoyleHD"))->GetBounds().BoxExtent.Z * 2.0;
					AddProp(TEXT("SM_GargoyleHD"), Loc, YawOf(FVector2D(Sx, Sy)), H > 1.0 ? 430.f / static_cast<float>(H) : 1.f);
				}
				else
				{
					AddProp(TEXT("SM_Gargoyle"), Loc, YawOf(FVector2D(Sx, Sy)), 1.9f * Kit);
				}
			}
		}
	};

	for (int32 Tier = 0; Tier < Tiers; ++Tier)
	{
		const float Share = Tiers == 1 ? 1.f : (Tier == 0 ? 0.5f : 0.5f / (Tiers - 1));
		const int32 Count = FMath::Max(1, FMath::RoundToInt32(Body * Share / MidH));
		for (int32 Index = 0; Index < Count; ++Index)
		{
			AddModule(Mid, FVector(C.X, C.Y, Z), Hx * T, Hy * T, ZS, Data);
			Z += MidH;
		}
		if (Tier < Tiers - 1)
		{
			AddModule(TEXT("SM_Setback"), FVector(C.X, C.Y, Z), Hx * T, Hy * T, 1.f, Data);
			AddBoxBase(C, TierStart, Z + 260.f, Hx * T, Hy * T);
			Gargoyles(Z + 260.f, Hx * T, Hy * T);
			TierStart = Z + 260.f;
			Z += 600.f;
			T *= 0.75f;
		}
	}
	AddBoxBase(C, TierStart, Z, Hx * T, Hy * T);

	int32 Crown = CrownParapet;
	const float Pick = R.FRand();
	if (Style == 0) { Crown = Pick < 0.35f ? CrownGable : (Pick < 0.65f ? CrownParapet : (Pick < 0.85f ? CrownSpire : CrownDome)); }
	else if (Style == 1) { Crown = Pick < 0.45f ? CrownDeco : (Pick < 0.7f ? CrownSpire : (Pick < 0.9f ? CrownParapet : CrownClock)); }
	else { Crown = Pick < 0.75f ? CrownParapet : CrownGable; }
	if (ForceCrown)
	{
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(GCrowns)); ++Index)
		{
			if (FCString::Strcmp(GCrowns[Index].Mesh, ForceCrown) == 0) { Crown = Index; }
		}
	}

	const FCrown& Def = GCrowns[Crown];
	const float CZ = FMath::Min(Hx, Hy) * T / 1200.f;
	AddModule(Def.Mesh, FVector(C.X, C.Y, Z), Hx * T, Hy * T, CZ, Data);
	for (int32 Index = 0; Index < Def.Num; ++Index)
	{
		const FCrownBox& Box = Def.Boxes[Index];
		AddBoxBase(C, Z + Box.Z0 * CZ, Z + Box.Z1 * CZ, Hx * T * Box.Frac, Hy * T * Box.Frac);
	}
	if (Crown == CrownParapet || Crown == CrownSpire)
	{
		Gargoyles(Z + (Crown == CrownParapet ? 120.f * CZ : 0.f), Hx * T, Hy * T);
	}
	if (OutRoof)
	{
		*OutRoof = FVector(C.X, C.Y, Z + Def.Boxes[0].Z1 * CZ);
	}
}

void ANocturneCity::AddDressing(const FVector2D& C, float BaseZ, float Hx, float Hy, float Height, int32 Style, const FVector2D& BlockCentre, FRandomStream& R)
{
	// Pick a wall that faces a street: away from the middle of the block.
	const FVector2D Out = C - BlockCentre;
	FVector2D N;
	if (Out.SizeSquared() < 100.f)
	{
		static const FVector2D Any[4] = { FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1) };
		N = Any[R.RandRange(0, 3)];
	}
	else if (FMath::Abs(Out.X) > FMath::Abs(Out.Y) + 1.f || (FMath::Abs(FMath::Abs(Out.X) - FMath::Abs(Out.Y)) <= 1.f && R.FRand() < 0.5f))
	{
		N = FVector2D(FMath::Sign(Out.X), 0.f);
	}
	else
	{
		N = FVector2D(0.f, FMath::Sign(Out.Y));
	}
	const FVector2D Tan(-N.Y, N.X);
	const float HalfN = FMath::Abs(N.X) > 0.5f ? Hx : Hy;
	const float HalfT = FMath::Abs(N.X) > 0.5f ? Hy : Hx;

	if (R.FRand() < (Style == 2 ? 0.12f : 0.3f))
	{
		const int32 Word = R.RandRange(0, static_cast<int32>(UE_ARRAY_COUNT(GNeonWords)) - 1);
		const FVector2D P = C + N * HalfN + Tan * (R.FRandRange(-0.6f, 0.6f) * HalfT);
		const FVector Loc(P.X, P.Y, BaseZ + R.FRandRange(600.f, 1400.f));
		AddNeon(GNeonWords[Word], Loc, N, R.FRandRange(1.6f, 2.3f) * Kit, R);
		if (Word < 3)
		{
			JazzSpots.Add(Loc);
		}
		if (NeonPoints.Num() <= 6)
		{
			UE_LOG(LogTemp, Display, TEXT("Nocturne: neon sign %d at %.0f %.0f %.0f facing %.0f %.0f"), Word, Loc.X, Loc.Y, Loc.Z, N.X, N.Y);
		}
	}
	if (Style != 1 && Height > 2200.f && R.FRand() < 0.4f)
	{
		const FVector2D P = C + N * HalfN + Tan * (R.FRandRange(-0.5f, 0.5f) * HalfT);
		AddProp(TEXT("SM_FireEscape"), FVector(P.X, P.Y, BaseZ), YawOf(N), Kit);
	}
}

void ANocturneCity::AddModule(const TCHAR* MeshName, const FVector& Loc, float Hx, float Hy, float ZScale, const float* Data3)
{
	FBatch& Batch = Modules.FindOrAdd(FName(MeshName));
	Batch.Transforms.Add(FTransform(FRotator::ZeroRotator, Loc, FVector(Hx / 1200.f * Kit, Hy / 1200.f * Kit, ZScale * Kit)));
	Batch.Data.Append(Data3, 3);
}

void ANocturneCity::AddProp(const TCHAR* MeshName, const FVector& Loc, float YawDeg, float Scale)
{
	AddProp(MeshName, Loc, YawDeg, FVector(Scale));
}

void ANocturneCity::AddProp(const TCHAR* MeshName, const FVector& Loc, float YawDeg, const FVector& Scale)
{
	Props.FindOrAdd(FName(MeshName)).Transforms.Add(FTransform(FRotator(0.f, YawDeg, 0.f), Loc, Scale));
}

void ANocturneCity::AddBox(const FVector& Centre, const FVector& Half)
{
	Boxes.Transforms.Add(FTransform(FRotator::ZeroRotator, Centre, Half / 50.0));
}

void ANocturneCity::AddBoxBase(const FVector2D& C, float Z0, float Z1, float Hx, float Hy)
{
	AddBox(FVector(C.X, C.Y, (Z0 + Z1) * 0.5), FVector(Hx, Hy, FMath::Max((Z1 - Z0) * 0.5f, 1.f)));
}

void ANocturneCity::AddSlab(FBatch& Batch, const FVector& Centre, const FVector& Half)
{
	Batch.Transforms.Add(FTransform(FRotator::ZeroRotator, Centre, Half / 50.0));
}

UInstancedStaticMeshComponent* ANocturneCity::MakeISM(const TCHAR* Label, UStaticMesh* Mesh, bool bCollide, int32 CustomFloats)
{
	const FString Name = FString::Printf(TEXT("ISM_%s"), Label).Replace(TEXT("|"), TEXT("_"));
	UInstancedStaticMeshComponent* Comp = NewObject<UInstancedStaticMeshComponent>(this, FName(*Name));
	Comp->SetStaticMesh(Mesh);
	Comp->SetMobility(EComponentMobility::Static);
	if (bCollide)
	{
		Comp->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	}
	else
	{
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (CustomFloats > 0)
	{
		Comp->SetNumCustomDataFloats(CustomFloats);
	}
	Comp->SetupAttachment(Root);
	Comp->RegisterComponent();
	Components.Add(Comp);
	return Comp;
}

void ANocturneCity::AddNeon(const TCHAR* MeshName, const FVector& Loc, const FVector2D& Outward, float Scale, FRandomStream& R)
{
	const int32 Tint = R.RandRange(0, 4);
	FBatch& Batch = Props.FindOrAdd(FName(MeshName));
	Batch.Transforms.Add(FTransform(FRotator(0.f, YawOf(Outward), 0.f), Loc, FVector(Scale)));
	Batch.Data.Add((Tint + 0.5f) / 5.f);
	Batch.Data.Add(R.FRand());
	Batch.Data.Add(0.f);
	NeonPoints.Add(Loc + FVector(Outward.X, Outward.Y, 0.0) * 260.0 - FVector(0.0, 0.0, 60.0));
	NeonTints.Add(GNeonTints[Tint]);
}

void ANocturneCity::Commit()
{
	UStaticMesh* Cube = Assets->Shape(TEXT("Cube"));

	if (UInstancedStaticMeshComponent* Comp = MakeISM(TEXT("Ground"), Cube, true, 0))
	{
		Comp->SetMaterial(0, Assets->Mat(TEXT("Street")));
		Comp->AddInstances(Ground.Transforms, false, false);
	}
	if (UInstancedStaticMeshComponent* Comp = MakeISM(TEXT("Sidewalks"), Cube, true, 0))
	{
		Comp->SetMaterial(0, Assets->Mat(TEXT("Sidewalk")));
		Comp->AddInstances(Sidewalks.Transforms, false, false);
	}
	if (UInstancedStaticMeshComponent* Comp = MakeISM(TEXT("Collision"), Cube, true, 0))
	{
		// With the kit imported these boxes are only felt, not seen. Without it they are the city.
		Comp->SetMaterial(0, Assets->Mat(TEXT("Facade")));
		Comp->SetHiddenInGame(bHasKit);
		Comp->SetCastShadow(!bHasKit);
		Comp->AddInstances(Boxes.Transforms, false, false);
	}

	for (const TPair<FName, FBatch>& Pair : Modules)
	{
		const FString Name = Pair.Key.ToString();
		UStaticMesh* Mesh = Assets->Mesh(*Name);
		if (!Mesh)
		{
			continue;
		}
		UInstancedStaticMeshComponent* Comp = MakeISM(*Name, Mesh, false, 3);
		Assets->Dress(Comp);
		Comp->AddInstances(Pair.Value.Transforms, false, false);
		const int32 Count = Pair.Value.Transforms.Num();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			for (int32 K = 0; K < 3; ++K)
			{
				Comp->SetCustomDataValue(Index, K, Pair.Value.Data[Index * 3 + K], false);
			}
		}
		Comp->MarkRenderStateDirty();
	}

	for (const TPair<FName, FBatch>& Pair : Props)
	{
		const FString Key = Pair.Key.ToString();
		FString MeshName = Key;
		FString Variant;
		Key.Split(TEXT("|"), &MeshName, &Variant);
		UStaticMesh* Mesh = Assets->Mesh(*MeshName);
		if (!Mesh)
		{
			continue;
		}
		const int32 Count = Pair.Value.Transforms.Num();
		const bool bHasData = Count > 0 && Pair.Value.Data.Num() == Count * 3;
		UInstancedStaticMeshComponent* Comp = MakeISM(*Key, Mesh, false, bHasData ? 3 : 0);
		Assets->Dress(Comp);
		if (Variant == TEXT("Parked"))
		{
			// Parked cars keep their lights off.
			for (const FName& Slot : Comp->GetMaterialSlotNames())
			{
				const FString SlotName = Slot.ToString();
				if (SlotName.Contains(TEXT("Head")) || SlotName.Contains(TEXT("Tail")))
				{
					Comp->SetMaterial(Comp->GetMaterialIndex(Slot), Assets->Mat(TEXT("Tire")));
				}
			}
		}
		if (MeshName == TEXT("SM_StreetLamp") || MeshName == TEXT("SM_Car") || MeshName.Contains(TEXT("Gargoyle")) || MeshName == TEXT("SM_FireEscape"))
		{
			Comp->SetCullDistances(30000, 45000);
		}
		if (MeshName == TEXT("SM_StreetLamp") || MeshName == TEXT("SM_Car") || MeshName.Contains(TEXT("Gargoyle")) || MeshName == TEXT("SM_FireEscape")
			|| MeshName.Contains(TEXT("Neon")))
		{
			// Small street furniture throws no moon shadow worth its cost in the shadow maps.
			Comp->SetCastShadow(false);
		}
		Comp->AddInstances(Pair.Value.Transforms, false, false);
		if (bHasData)
		{
			for (int32 Index = 0; Index < Count; ++Index)
			{
				for (int32 K = 0; K < 3; ++K)
				{
					Comp->SetCustomDataValue(Index, K, Pair.Value.Data[Index * 3 + K], false);
				}
			}
			Comp->MarkRenderStateDirty();
		}
	}

	// Dark water around the islands.
	if (UStaticMesh* Plane = Assets->Shape(TEXT("Plane")))
	{
		UStaticMeshComponent* Water = NewObject<UStaticMeshComponent>(this, TEXT("Water"));
		Water->SetStaticMesh(Plane);
		Water->SetMobility(EComponentMobility::Static);
		Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Water->SetMaterial(0, Assets->Mat(TEXT("Water")));
		Water->SetupAttachment(Root);
		Water->SetRelativeLocation(FVector(0.0, 0.0, WaterLevel));
		Water->SetRelativeScale3D(FVector(CellsX * Pitch / 100.0 * 2.5, CellsY * Pitch / 100.0 * 2.5, 1.0));
		Water->RegisterComponent();
	}

	Modules.Empty();
	Props.Empty();
	Boxes = FBatch();
	Ground = FBatch();
	Sidewalks = FBatch();
}

// ============================================================================ lamp lights

void ANocturneCity::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	LampTimer -= DeltaSeconds;
	if (LampTimer <= 0.f)
	{
		LampTimer = 0.25f;
		UpdateLampLights();
	}
}

void ANocturneCity::UpdateLampLights()
{
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Camera || LampPoints.Num() == 0)
	{
		return;
	}
	const FVector View = Camera->GetCameraLocation();
	const FVector Ahead = View + Camera->GetCameraRotation().Vector() * 1500.0;
	const FIntPoint Cell = CellAt(Ahead);
	UpdateNeonLights(Ahead);

	// Nearest lamps in the surrounding blocks.
	TArray<TPair<float, int32>> Near;
	for (int32 Dy = -2; Dy <= 2; ++Dy)
	{
		for (int32 Dx = -2; Dx <= 2; ++Dx)
		{
			const int32 X = Cell.X + Dx;
			const int32 Y = Cell.Y + Dy;
			if (X < 0 || Y < 0 || X >= CellsX || Y >= CellsY)
			{
				continue;
			}
			const int32 First = CellLampFirst[Y * CellsX + X];
			if (First < 0)
			{
				continue;
			}
			for (int32 Index = 0; Index < LampsPerBlock; ++Index)
			{
				Near.Emplace(static_cast<float>(FVector::DistSquared(LampPoints[First + Index], Ahead)), First + Index);
			}
		}
	}
	Near.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });

	const int32 Want = FMath::Min3(Near.Num(), LampLights.Num(), FMath::Clamp(LampLightCount, 0, MaxLampLights));
	TSet<int32> Wanted;
	for (int32 Index = 0; Index < Want; ++Index)
	{
		Wanted.Add(Near[Index].Value);
	}

	// Lights already on a wanted lamp stay put; the rest move to the lamps that have none.
	LampAssigned.SetNum(LampLights.Num());
	TArray<int32> Free;
	for (int32 Index = 0; Index < LampLights.Num(); ++Index)
	{
		if (LampLights[Index]->IsVisible() && Wanted.Contains(LampAssigned[Index]))
		{
			Wanted.Remove(LampAssigned[Index]);
		}
		else
		{
			Free.Add(Index);
		}
	}
	for (const int32 Lamp : Wanted)
	{
		if (Free.Num() == 0)
		{
			break;
		}
		const int32 Index = Free.Pop();
		LampAssigned[Index] = Lamp;
		LampLights[Index]->SetWorldLocation(LampPoints[Lamp]);
		LampLights[Index]->SetIntensity(LampCandela);
		LampLights[Index]->SetVolumetricScatteringIntensity(LampFogScattering);
		LampLights[Index]->SetVisibility(true);
	}
	for (const int32 Index : Free)
	{
		LampLights[Index]->SetVisibility(false);
	}
}

void ANocturneCity::UpdateNeonLights(const FVector& Ahead)
{
	if (NeonPoints.Num() == 0)
	{
		return;
	}
	TArray<TPair<float, int32>> Near;
	const float MaxSq = FMath::Square(10000.f);
	for (int32 Index = 0; Index < NeonPoints.Num(); ++Index)
	{
		const float DistSq = static_cast<float>(FVector::DistSquared(NeonPoints[Index], Ahead));
		if (DistSq < MaxSq)
		{
			Near.Emplace(DistSq, Index);
		}
	}
	Near.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });

	const int32 Want = FMath::Min(Near.Num(), NeonLights.Num());
	TSet<int32> Wanted;
	for (int32 Index = 0; Index < Want; ++Index)
	{
		Wanted.Add(Near[Index].Value);
	}

	NeonAssigned.SetNum(NeonLights.Num());
	TArray<int32> Free;
	for (int32 Index = 0; Index < NeonLights.Num(); ++Index)
	{
		if (NeonLights[Index]->IsVisible() && Wanted.Contains(NeonAssigned[Index]))
		{
			Wanted.Remove(NeonAssigned[Index]);
		}
		else
		{
			Free.Add(Index);
		}
	}
	for (const int32 Sign : Wanted)
	{
		if (Free.Num() == 0)
		{
			break;
		}
		const int32 Index = Free.Pop();
		NeonAssigned[Index] = Sign;
		NeonLights[Index]->SetWorldLocation(NeonPoints[Sign]);
		NeonLights[Index]->SetLightColor(NeonTints[Sign]);
		NeonLights[Index]->SetIntensity(NeonCandela);
		NeonLights[Index]->SetVisibility(true);
	}
	for (const int32 Index : Free)
	{
		NeonLights[Index]->SetVisibility(false);
	}
}

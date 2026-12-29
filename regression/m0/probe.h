/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file probe.h Shared headless test helpers. */

#ifndef REGRESSION_PROBE_H
#define REGRESSION_PROBE_H

struct Train;
const Train *BuildService(uint y, uint entry, uint exit);
void CheckFollow(const Train *train, int32_t z16);
void CheckSurfaceView();
void CreateSurfaceRailExample(const std::string &input, const std::string &output);
void CheckRailDesign(const std::string &input, const std::string &output);
void CheckPlateau(const std::string &input, const std::string &output);
void CheckInvestment(const std::string &input, const std::string &output);
void CheckCrossings(std::string_view mode, const std::string &input, const std::string &output);
void CheckMainLine(const std::string &input, const std::string &output);
void CheckUrban(const std::string &input, const std::string &output);
void CheckGeometry(std::string_view mode, const std::string &input, const std::string &output, const std::string &extended);
void CheckPortalPassage(const std::string &input, const std::string &output);
void Require(bool ok, const char *message);
void FlatWorld(uint8_t bits);
void LoadGame(const std::string &filename);
void SaveCopy(const std::string &filename);
void BuildUnderground(const std::string &before, const std::string &after, const std::string &extended);
void CheckUnderground(const std::string &filename, const std::string &classic);

#endif /* REGRESSION_PROBE_H */
